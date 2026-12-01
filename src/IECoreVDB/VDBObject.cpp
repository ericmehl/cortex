//////////////////////////////////////////////////////////////////////////
//
//  Copyright (c) 2017, John Haddon. All rights reserved.
//
//  Redistribution and use in source and binary forms, with or without
//  modification, are permitted provided that the following conditions are
//  met:
//
//     * Redistributions of source code must retain the above copyright
//       notice, this list of conditions and the following disclaimer.
//
//     * Redistributions in binary form must reproduce the above copyright
//       notice, this list of conditions and the following disclaimer in the
//       documentation and/or other materials provided with the distribution.
//
//     * Neither the name of Image Engine Design nor the names of any
//       other contributors to this software may be used to endorse or
//       promote products derived from this software without specific prior
//       written permission.
//
//  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
//  IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
//  THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
//  PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
//  CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
//  EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
//  PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
//  PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
//  LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
//  NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
//  SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
//////////////////////////////////////////////////////////////////////////

#include "IECoreVDB/VDBObject.h"

#include "IECore/Exception.h"
#include "IECore/MessageHandler.h"
#include "IECore/MurmurHash.h"
#include "IECore/SimpleTypedData.h"

#include "openvdb/io/Stream.h"
#include "openvdb/openvdb.h"

#include "boost/iostreams/categories.hpp"
#include "boost/iostreams/stream.hpp"

#include <algorithm>

using namespace IECore;
using namespace IECoreVDB;

namespace
{

IECore::DataPtr metadata( openvdb::Metadata *data )
{
	if( data->typeName() == openvdb::StringMetadata::staticTypeName() )
	{
		return new StringData( static_cast<openvdb::StringMetadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::Int64Metadata::staticTypeName() )
	{
		return new Int64Data( static_cast<openvdb::Int64Metadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::Int32Metadata::staticTypeName() )
	{
		return new IntData( static_cast<openvdb::Int32Metadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::FloatMetadata::staticTypeName() )
	{
		return new FloatData( static_cast<openvdb::FloatMetadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::DoubleMetadata::staticTypeName() )
	{
		return new DoubleData( static_cast<openvdb::DoubleMetadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::BoolMetadata::staticTypeName() )
	{
		return new BoolData( static_cast<openvdb::BoolMetadata *>( data )->value() );
	}
	else if( data->typeName() == openvdb::Vec3IMetadata::staticTypeName() )
	{
		const openvdb::Vec3i &v = static_cast<openvdb::Vec3IMetadata *>( data )->value();
		return new V3iData( Imath::V3i( v.x(), v.y(), v.z() ) );
	}

	return nullptr;
}

}  // namespace

namespace
{

//! Calculate the worldspace bounds - 0.5 padding required to include the full volume and not the bound of the voxel centres.
template<typename T>
Imath::Box<Imath::Vec3<T> > worldBound( const openvdb::GridBase *grid, float padding = 0.50f )
{
	openvdb::CoordBBox vdbBbox;
	try
	{
		vdbBbox.min() = openvdb::Coord( grid->metaValue<openvdb::Vec3i>( grid->META_FILE_BBOX_MIN ) );
		vdbBbox.max() = openvdb::Coord( grid->metaValue<openvdb::Vec3i>( grid->META_FILE_BBOX_MAX ) );
	}
	catch( ... )
	{
		// If we don't have metadata available, then hopefully it's because the vdb was freshly created and
		// hasn't been saved to file yet, which should mean it's fully loaded, and we can call
		// evalActiveVoxelBoundingBox.
		// \todo : Can we guarantee that every VDB either is loaded, or has metadata?
		vdbBbox = grid->evalActiveVoxelBoundingBox();
	}

	openvdb::Vec3d offset = openvdb::Vec3d( padding );
	openvdb::BBoxd indexBounds = openvdb::BBoxd( vdbBbox.min() - offset, vdbBbox.max() + offset );
	openvdb::BBoxd worldBounds = grid->transform().indexToWorld( indexBounds );
	openvdb::Vec3d minBB = worldBounds.min();
	openvdb::Vec3d maxBB = worldBounds.max();

	return Imath::Box<Imath::Vec3<T> >( Imath::Vec3<T>( minBB[0], minBB[1], minBB[2] ), Imath::Vec3<T>( maxBB[0], maxBB[1], maxBB[2] ) );
}


//! allow hashing via a io stream interface.
struct MurmurHashSink
{
	typedef char char_type;
	typedef boost::iostreams::sink_tag category;

	MurmurHashSink(MurmurHash &hash)
	: hash(hash)
	{
	}

	std::streamsize write( const char *s, std::streamsize n )
	{
		hash.append( s, n );
		return n;
	}

	MurmurHash &hash;
};

const bool g_initialised = [] () {

	openvdb::initialize();

	/// \todo Remove when we upgrade to OpenVDB 13.
	using HalfTree = openvdb::tree::Tree4<openvdb::math::half, 5, 4, 3>::Type;
	using HalfGrid = openvdb::Grid<HalfTree>;
	if( !HalfGrid::isRegistered() )
	{
		HalfGrid::registerGrid();
	}

	return true;

} ();


}  // namespace

IE_CORE_DEFINEOBJECTTYPEDESCRIPTION( VDBObject );

const unsigned int VDBObject::m_ioVersion = 0;

VDBObject::VDBObject()
{
}

VDBObject::~VDBObject()
{
}

std::vector<VDBObjectPtr> VDBObject::loadFile( const std::string &fileName )
{
	std::unordered_map<int, VDBObjectPtr> gridMap;

	auto vdbFile = std::make_unique<openvdb::io::File>( fileName );
	vdbFile->open();

	for( auto it = vdbFile->beginName(), eIt = vdbFile->endName(); it != eIt; ++it )
	{
		const size_t bracketPosition = it.gridName().find( '[' );

		const std::string gridName = it.gridName().substr( 0, bracketPosition );

		Index index;
		try
		{
			index = bracketPosition != std::string::npos ? std::stoi( it.gridName().substr( bracketPosition + 1 ) ) : Index();
		}
		catch( std::exception &e )
		{
			/// \todo What now?
			throw IECore::Exception( e.what() );
		}

		auto mapIt = gridMap.find( index.value_or( -1 ) );
		if( mapIt == gridMap.end() )
		{
			VDBObjectPtr o = new VDBObject();
			o->insertField( fileName, gridName, gridName, index );
			mapIt = gridMap.insert( { index.value_or( -1 ), o } ).first;
		}
		mapIt->second->insertField( fileName, gridName, gridName, index );
	}

	vdbFile->close();

	std::vector<VDBObjectPtr> result;
	result.reserve( gridMap.size() );
	for( const auto &[index, vdbObject] : gridMap )
	{
		result.push_back( std::move( vdbObject ) );
	}

	return result;
}

VDBObject::ConstFieldPtr VDBObject::readableField( const std::string &fieldName ) const
{
	auto it = m_fields.find( fieldName );
	if ( it != m_fields.end() )
	{
		return it->second;
	}

	return nullptr;
}

VDBObject::FieldPtr VDBObject::writableField( const std::string &fieldName )
{
	auto it = m_fields.find( fieldName );
	if ( it != m_fields.end() )
	{
		it->second->m_lockedFile.reset();
		return it->second;
	}

	return nullptr;
}

std::vector<std::string> VDBObject::fieldNames() const
{
	std::vector<std::string> outputFieldNames;
	outputFieldNames.reserve( m_fields.size() );
	for( const auto &it : m_fields )
	{
		outputFieldNames.push_back( it.first );
	}
	return outputFieldNames;
}

void VDBObject::insertField( const std::string &fileName, const std::string &fieldName, const std::string &gridName, const Index index )
{
	std::shared_ptr<LockedFile> lockedFile;
	for( const auto &[name, field] : m_fields )
	{
		if( field->fileName() == fileName )
		{
			lockedFile = field->m_lockedFile;
		}
	}
	if( !lockedFile )
	{
		lockedFile = std::make_shared<LockedFile>( new openvdb::io::File( fileName ) );
		// prevents a local tmp copy of the VDB for all file sizes
		// if this is not set then  small VDB files are copied locally before reading
		lockedFile->file->setCopyMaxBytes( 0 );
	}

	lockedFile->file->open(); //lazy loading of grid data is default enabling OPENVDB_DISABLE_DELAYED_LOAD will load the grids up front

	const std::string uniqueName = gridName + ( index ? ( "[" + std::to_string( index.value() ) + "]" ) : "" );
	openvdb::GridBase::Ptr grid = lockedFile->file->readGridMetadata( uniqueName );
	insertField( fieldName, new Field( grid, lockedFile, index ) );

	lockedFile->file->close();
}

void VDBObject::insertField( const std::string &fieldName, FieldPtr field )
{
	auto [it, inserted] = m_fields.insert( { fieldName, field } );
	if( !inserted )
	{
		/// \todo What now?
	}
}

void VDBObject::removeField( const std::string &fieldName )
{
	auto it = m_fields.find( fieldName );

	if ( it != m_fields.end() )
	{
		m_fields.erase( it );
	}
}

Imath::Box3f VDBObject::bound() const
{
	Imath::Box3f combinedBounds;

	for( const auto &[name, field] : m_fields )
	{
		combinedBounds.extendBy( field->bound() );
	}

	return combinedBounds;
}

bool VDBObject::isEqualTo( const IECore::Object *other ) const
{
	if( !IECoreScene::VisibleRenderable::isEqualTo( other ) )
	{
		return false;
	}

	const VDBObject *vdbObject = runTimeCast<const VDBObject>( other );

	if( !vdbObject )
	{
		return false;
	}

	if ( m_fields.size() != vdbObject->m_fields.size() )
	{
		return false;
	}

	for ( const auto &[name, field] : m_fields )
	{
		const auto itOther = vdbObject->m_fields.find( name );
		if ( itOther == vdbObject->m_fields.end() )
		{
			return false;
		}

		if (itOther->second->hash() != field->hash())
		{
			return false;
		}
	}

	return true;
}

void VDBObject::hash( IECore::MurmurHash &h ) const
{
	IECoreScene::VisibleRenderable::hash( h );

	for( const auto &[name, field] : m_fields )
	{
		h.append( name );
		h.append( field->fileName() );
		h.append( field->hash() );
	}
}

void VDBObject::copyFrom( const IECore::Object *other, IECore::Object::CopyContext *context )
{
	IECoreScene::VisibleRenderable::copyFrom( other, context );

	const VDBObject *vdbObject = runTimeCast<const VDBObject>( other );

	if( !vdbObject )
	{
		return;
	}

	m_fields = vdbObject->m_fields;
}

void VDBObject::save( IECore::Object::SaveContext *context ) const
{
	IECoreScene::VisibleRenderable::save( context );
	throw IECore::NotImplementedException( "VDBObject::save" );
}

void VDBObject::load( IECore::Object::LoadContextPtr context )
{
	IECoreScene::VisibleRenderable::load( context );
	throw IECore::NotImplementedException( "VDBObject::load" );
}

void VDBObject::memoryUsage( IECore::Object::MemoryAccumulator &acc ) const
{
	IECoreScene::VisibleRenderable::memoryUsage( acc );

	for( const auto & [name, field] : m_fields )
	{
		acc.accumulate( field.get(), field->memUsage() );
	}
}

std::string VDBObject::fileName() const
{
	std::string commonFileName;
	for( const auto &[name, field] : m_fields )
	{
		if( field->fileName().empty() )
		{
			return std::string();
		}

		if( commonFileName.empty() )
		{
			commonFileName = field->fileName();
			continue;
		}

		if( commonFileName != field->fileName() )
		{
			return std::string();
		}
	}
	return commonFileName;
}

VDBObject::Field::Field( openvdb::GridBase::Ptr grid, std::shared_ptr<LockedFile> file, const VDBObject::Index index ) :
	m_grid( grid ), m_lockedFile( file ), m_index( index ), m_hash( hashInternal() )
{
}

IECore::CompoundObjectPtr VDBObject::Field::metadata() const
{
	/// \todo Search metadata for the name.
	// Or evalActiveVoxelBoundingBox() or activeVoxelCount() to compute statistics

	m_grid->addStatsMetadata();

	CompoundObjectPtr result = new CompoundObject();

	for( auto it = m_grid->beginMeta(), eIt = m_grid->endMeta(); it != eIt; ++it )
	{
		if( DataPtr m = ::metadata( it->second.get() ) )
		{
			result->members()[it->first] = m;
		}
		else
		{
			IECore::msg(
				IECore::MessageHandler::Warning,
				"VDBObject::metadata",
				"'{}' has unsupported metadata type: '{}'", it->first, it->second->typeName()
			);
		}
	}

	/// \todo Add on stats metadata

	return result;
}

openvdb::GridBase::ConstPtr VDBObject::Field::grid() const
{
	auto tmp = m_lockedFile;
	if ( tmp && tmp->file )
	{
		std::lock_guard<std::recursive_mutex> l( tmp->mutex );

		m_grid = tmp->file->readGrid( gridName() );
	}
	return m_grid;
}

openvdb::GridBase::Ptr VDBObject::Field::grid()
{
	auto tmp = m_lockedFile;
	if ( tmp && tmp->file )
	{
		std::lock_guard<std::recursive_mutex> l( tmp->mutex );

		m_grid = tmp->file->readGrid( gridName() );

		if( m_grid.use_count() > 1 )
		{
			m_grid = m_grid->deepCopyGrid();
			m_lockedFile.reset();
			m_hash = hash();
		}
	}
	return m_grid;
}

std::string VDBObject::Field::fileName() const
{
	if( m_lockedFile )
	{
		return m_lockedFile->file->filename();
	}
	return std::string();
}

MurmurHash VDBObject::Field::hash() const
{
	return m_hash;
}

std::string VDBObject::Field::gridName() const
{
	return m_grid->getName() + ( m_index ? ( "[" + std::to_string( m_index.value() ) + "]" ) : "" );
}

Imath::Box3f VDBObject::Field::bound() const
{
	return worldBound<float>( m_grid.get() );
}

MurmurHash VDBObject::Field::hashInternal() const
{
	IECore::MurmurHash h;

	MurmurHashSink sink( h );
	boost::iostreams::stream<MurmurHashSink> hashStream( sink );

	openvdb::io::StreamMetadata::Ptr streamMetadata ( new openvdb::io::StreamMetadata() );
	openvdb::io::setStreamMetadataPtr( hashStream, streamMetadata );

	m_grid->writeMeta( hashStream );
	m_grid->writeTopology( hashStream );
	m_grid->writeBuffers( hashStream );
	m_grid->writeTransform( hashStream );

	if( m_index )
	{
		h.append( m_index.value() );
	}
	if( m_lockedFile )
	{
		h.append( m_lockedFile->file->filename() );
	}

	return h;
}

size_t VDBObject::Field::memUsage() const
{
	return m_grid->memUsage();
}
