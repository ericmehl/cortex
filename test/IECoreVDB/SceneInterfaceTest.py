##########################################################################
#
#  Copyright (c) 2017, Image Engine Design Inc. All rights reserved.
#
#  Redistribution and use in source and binary forms, with or without
#  modification, are permitted provided that the following conditions are
#  met:
#
#      * Redistributions of source code must retain the above
#        copyright notice, this list of conditions and the following
#        disclaimer.
#
#      * Redistributions in binary form must reproduce the above
#        copyright notice, this list of conditions and the following
#        disclaimer in the documentation and/or other materials provided with
#        the distribution.
#
#      * Neither the name of Image Engine Design Inc nor the names of
#        any other contributors to this software may be used to endorse or
#        promote products derived from this software without specific prior
#        written permission.
#
#  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
#  IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
#  THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
#  PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
#  CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
#  EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
#  PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
#  PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
#  LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
#  NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
#  SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
##########################################################################

import os
import imath

import IECore
import IECoreScene
import IECoreVDB

from VDBTestCase import VDBTestCase

class SceneInterfaceTest( VDBTestCase ) :
	def setUp( self ) :
		VDBTestCase.setUp( self )
		self.multiSourcePath = os.path.join(self.dataDir, "multiGrid.vdb")
		self.singleSourcePath = os.path.join( self.dataDir, "smoke.vdb" )
		# \todo Add a mipmapped sample

	def testCanLoading( self ) :
		self.assertEqual( self.sceneInterface.hasObject(), True )
		self.assertEqual( self.sceneInterface.fileName(), self.sourcePath )
		self.assertEqual( self.sceneInterface.pathAsString(), "/" )
		self.assertEqual( self.sceneInterface.name(), "" )
		self.assertEqual( self.sceneInterface.hasBound(), True )

	def testVDBChildNames( self ) :

		singleInterface = IECoreScene.SceneInterface.create( self.singleSourcePath, IECore.IndexedIO.OpenMode.Read )
		self.assertEqual( singleInterface.childNames(), ["vdb"] )

		multiInterface = IECoreScene.SceneInterface.create( self.multiSourcePath, IECore.IndexedIO.OpenMode.Read )
		self.assertEqual( multiInterface.childNames(), ["vdb", "vdb1"] )

	def testCanGetChildVDBLocation( self ):
		for child in [ "vdb", "vdb1" ] :
			with self.subTest( child = child ) :
				self.assertEqual( self.sceneInterface.hasChild(child), True)
				childSceneInterface = self.sceneInterface.child(child)
				self.assertEqual( childSceneInterface.childNames(), [])

	def testIdentityTransform( self ) :
		matrixArray = [
			1, 0, 0, 0,
			0, 1, 0, 0,
			0, 0, 1, 0,
			0, 0, 0, 1
		]

		m44 = imath.M44d( *matrixArray )
		m44Data = IECore.M44dData( m44 )

		transformData = self.sceneInterface.readTransform( 0.0 )
		self.assertEqual(transformData, m44Data)

		transform = self.sceneInterface.readTransformAsMatrix( 0.0 )
		self.assertEqual(transform, m44)

	def testCanReadBounds( self ) :
		bound = self.sceneInterface.readBound( 0.0 )

		expectedBound = imath.Box3d(
			imath.V3d( [-6.9, -0.1, -2.0] ),
			imath.V3d( [26.7, 6.4, 5.3] )
		)

		for i in range( 0, 3 ) :
			self.assertAlmostEqual( bound.min()[i], expectedBound.min()[i], places = 5 )
			self.assertAlmostEqual( bound.max()[i], expectedBound.max()[i], places = 5 )

	def testCanReadSingleVDBObject( self ) :
		singleInterface = IECoreScene.SceneInterface.create( self.singleSourcePath, IECore.IndexedIO.OpenMode.Read )
		vdb = singleInterface.child( "vdb" )
		vdbObject = vdb.readObject( 0.0 )

		self.assertTrue( isinstance( vdbObject, IECoreVDB.VDBObject ) )
		self.assertEqual( vdbObject.gridNames(), ["density" ] )

	def testCanReadMultiVDBObject( self ) :
		multiInterface = IECoreScene.SceneInterface.create( self.multiSourcePath, IECore.IndexedIO.OpenMode.Read )

		for child in [ "vdb", "vdb1" ] :
			with self.subTest( child = child ) :
				vdb = multiInterface.child( child )
				vdbObject = vdb.readObject( 0.0 )

				self.assertTrue( isinstance( vdbObject, IECoreVDB.VDBObject ) )
				self.assertEqual( vdbObject.gridNames(), ["density", "flame", "vel", "temperature" ] )

	def testHashesDontChangeOverTime( self ) :
		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.TransformHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.TransformHash, 1.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.AttributesHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.AttributesHash, 1.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 1.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 1.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 1.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.HierarchyHash, 0.0 ),
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.HierarchyHash, 1.0 )
		)

	def testHashesForRootAndSingleVDBLocation( self ):
		sourcePath = os.path.join(self.dataDir, "smoke.vdb")
		sceneInterface = IECoreScene.SceneInterface.create( sourcePath, IECore.IndexedIO.OpenMode.Read )

		childSceneInterface = sceneInterface.child( "vdb" )

		self.assertNotEqual(
			sceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 ),
			childSceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 )
		)

		self.assertNotEqual(
			sceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 ),
			childSceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 )
		)

		self.assertEqual(
			sceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 0.0 ),
			childSceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 0.0 )
		)

	def testHashesForRootAndMultipleVDBLocations( self ):
		for child in [ "vdb", "vdb1" ] :
			with self.subTest( child = child ) :
				childSceneInterface = self.sceneInterface.child( child )

				self.assertNotEqual(
					self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 ),
					childSceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 )
				)

				self.assertNotEqual(
					self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 ),
					childSceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 )
				)

				self.assertNotEqual(
					self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 0.0 ),
					childSceneInterface.hash( IECoreScene.SceneInterface.HashType.BoundHash, 0.0 )
				)

	def testHashesDifferentFiles( self ):
		sourcePath = os.path.join(self.dataDir, "sphere.vdb")
		sphereRoot = IECoreScene.SceneInterface.create( sourcePath, IECore.IndexedIO.OpenMode.Read )

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 ),
			sphereRoot.hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 )
		)

		self.assertEqual(
			self.sceneInterface.child("vdb").hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 ),
			sphereRoot.child("vdb").hash( IECoreScene.SceneInterface.HashType.ChildNamesHash, 0.0 )
		)

		self.assertEqual(
			self.sceneInterface.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 ),
			sphereRoot.hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 )
		)

		self.assertNotEqual(
			self.sceneInterface.child("vdb").hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 ),
			sphereRoot.child("vdb").hash( IECoreScene.SceneInterface.HashType.ObjectHash, 0.0 )
		)

	def testSets( self ):
		# VDB Scene doesn't support sets and it should return an empty set
		# and the hash should be unchanging for any location / setname / vdb file
		sourcePath = os.path.join(self.dataDir, "sphere.vdb")
		sphereRoot = IECoreScene.SceneInterface.create( sourcePath, IECore.IndexedIO.OpenMode.Read )

		vdb = sphereRoot.child( "vdb" )

		# we don't support sets in vdb scenes
		self.assertEqual( vdb.setNames(), [] )

		# all locations should have the same setHash
		self.assertEqual( vdb.hashSet("a"), sphereRoot.hashSet("b") )

		sourcePath = os.path.join(self.dataDir, "smoke.vdb")
		smokeRoot = IECoreScene.SceneInterface.create( sourcePath, IECore.IndexedIO.OpenMode.Read )

		vdb2 = smokeRoot.child( "vdb" )
		self.assertEqual( vdb.hashSet("c"), vdb2.hashSet("d") )
		self.assertEqual( vdb2.hashSet("f"), smokeRoot.hashSet("e") )

	def testMissingChildBehaviour( self ) :
		with self.assertRaises(RuntimeError):
			self.sceneInterface.child("noChildHere", IECoreScene.SceneInterface.MissingBehaviour.ThrowIfMissing )

		c = self.sceneInterface.child("noChildHere", IECoreScene.SceneInterface.MissingBehaviour.NullIfMissing )
		self.assertEqual(c, None)

		with self.assertRaises(RuntimeError):
			c = self.sceneInterface.child("noChildHere", IECoreScene.SceneInterface.MissingBehaviour.CreateIfMissing )

	def testHasChild( self ) :
		self.assertTrue( self.sceneInterface.hasChild("vdb") )
		self.assertFalse( self.sceneInterface.hasChild("noChild") )

		vdb = self.sceneInterface.child( "vdb" )
		self.assertFalse( vdb.hasChild("noChild") )


if __name__ == "__main__":
	unittest.main()
