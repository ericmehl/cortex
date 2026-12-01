//////////////////////////////////////////////////////////////////////////
//
//  Copyright (c) 2017, John Haddon. All rights reserved.
//
//  Redistribution and use in source and binary forms, with or without
//  modification, are permitted provided that the following conditions are
//  met:
//
//      * Redistributions of source code must retain the above
//        copyright notice, this list of conditions and the following
//        disclaimer.
//
//      * Redistributions in binary form must reproduce the above
//        copyright notice, this list of conditions and the following
//        disclaimer in the documentation and/or other materials provided with
//        the distribution.
//
//      * Neither the name of John Haddon nor the names of
//        any other contributors to this software may be used to endorse or
//        promote products derived from this software without specific prior
//        written permission.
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

#ifndef IECOREVDB_VDBOBJECT_H
#define IECOREVDB_VDBOBJECT_H

#include "IECoreVDB/Export.h"
#include "IECoreVDB/TypeIds.h"

#include "IECoreScene/VisibleRenderable.h"

#include "IECore/CompoundObject.h"
#include "IECore/Export.h"
#include "IECore/Object.h"
#include "IECore/VectorTypedData.h"

#include "openvdb/openvdb.h"

IECORE_PUSH_DEFAULT_VISIBILITY
#include "Imath/ImathBox.h"
IECORE_POP_DEFAULT_VISIBILITY

#include <optional>
#include <unordered_map>

namespace IECoreVDB
{

IE_CORE_FORWARDDECLARE( VDBObject );

class IECOREVDB_API VDBObject : public IECoreScene::VisibleRenderable
{

	private :

		// Grid instances can share trees with other instances, so reading
		// grid data from file needs to be done by one thread at a time.
		struct LockedFile
		{
			LockedFile( openvdb::io::File* file ) : file( file )
			{}

			std::unique_ptr<openvdb::io::File> file;
			std::recursive_mutex mutex;
		};

	public :

		using Index = std::optional<int>;

		struct IECOREVDB_API Field : public IECore::RefCounted
		{
			// Returns the path to the file the field is sourced from or empty string
			// if the grid data has been modified since loading.
			std::string fileName() const;
			IECore::MurmurHash hash() const;
			IECore::CompoundObjectPtr metadata() const;
			// Returns a read-only pointer to the grid data.
			openvdb::GridBase::ConstPtr grid() const;
			// Returns a writable copy of the grid data.
			openvdb::GridBase::Ptr grid();
			// Returns the unique grid name, including index suffix if any.
			std::string gridName() const;
			Imath::Box3f bound() const;

			private:

				friend class VDBObject;

				Field( openvdb::GridBase::Ptr grid, std::shared_ptr<LockedFile> file, const Index index );

				IECore::MurmurHash hashInternal() const;
				size_t memUsage() const;

				mutable openvdb::GridBase::Ptr m_grid;
				mutable std::shared_ptr<LockedFile> m_lockedFile;
				const Index m_index;

				mutable IECore::MurmurHash m_hash;
		};

		IE_CORE_DECLAREPTR( Field );

		VDBObject();

		IE_CORE_DECLAREEXTENSIONOBJECT( IECoreVDB::VDBObject, VDBObjectTypeId, IECoreScene::VisibleRenderable );

		// Returns a list of VDBObject to represent all grids contained in the given file. If multiple grids
		// have the same name, each VDBObject will hold fields with the same grid index.
		static std::vector<VDBObjectPtr> loadFile( const std::string &fileName );

		// Inserts a field.
		/// \todo What to do if fieldName exists?
		void insertField( const std::string &filename, const std::string &fieldName, const std::string &gridName, const Index index );
		void removeField( const std::string &name );

		ConstFieldPtr readableField( const std::string &fieldName ) const;
		FieldPtr writableField( const std::string &fieldName );

		std::vector<std::string> fieldNames() const;

		Imath::Box3f bound() const override;

		// Returns the path to the VDB file holding all of the fields. Returns empty string
		// if any field's grid data has been modified or if fields are sourced from multiple files.
		// Note that if this returns non-empty, it means that all of the fields are contained
		// within the file, but not necessarily that all of the file's grids are contained
		// in this object.
		std::string fileName() const;

	protected :

		virtual ~VDBObject();

	private :

		void insertField( const std::string &fieldName, FieldPtr field );

		static const unsigned int m_ioVersion;

		std::unordered_map<std::string, FieldPtr> m_fields;

};

} // namespace IECoreVDB

#endif // IECOREVDB_VDBOBJECT_H
