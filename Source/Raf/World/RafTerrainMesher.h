#pragma once

#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "RafBiomeField.h"

class FRafTerrainField;

/** One generated terrain chunk: a cube of the world, the chunk size on each side */
struct FRafTerrainChunkMesh
{
	/** Chunk coordinates: the chunk covers X to X+1, Y to Y+1 and Z to Z+1, times the chunk size */
	FIntVector Chunk = FIntVector::ZeroValue;

	/** World position of the chunk's lowest corner. Vertices are relative to it, so the mesh keeps its precision far from the world origin. */
	FVector Origin = FVector::ZeroVector;

	/**
	 *  The surface, relative to Origin, with normals and UVs, and skirts when the layout asks for them. Empty when the
	 *  chunk is all water or all rock, or holds only slivers too thin to collide with.
	 */
	UE::Geometry::FDynamicMesh3 Mesh;

	/** Triangles the mesh refused because they would have made an edge with more than two faces. Each one leaves a small hole. */
	int32 RejectedTriangleCount = 0;

	/** Hash of the vertex positions and triangles, for checking that two machines built the same terrain */
	uint32 Hash = 0;

	/** Hash of the paint, for checking that two machines paint the same biomes. 0 when the chunk wasn't painted. */
	uint32 PaintHash = 0;

	/** Paint version of the world generator the chunk was painted for; see ARafWorldGenerator */
	int32 PaintVersion = INDEX_NONE;

	/** Seconds the build took, painting included */
	double BuildSeconds = 0.0;
};

/** How one level of detail builds its chunks. Machines that compare a chunk's hash must build it with the same layout. */
struct FRafTerrainChunkLayout
{
	/** Width of a chunk in centimeters, a multiple of CellSize. Chunk coordinates count in it. */
	int32 ChunkSize = 3200;

	/** Size of the cells marching cubes builds the surface from, in centimeters */
	int32 CellSize = 400;

	/** Spacing of the world-aligned grid the caves are sampled on, in centimeters */
	int32 CaveStep = 200;

	/**
	 *  Spacing the paint is sampled at, in centimeters. The paint lives on the vertices, so with bigger cells than this
	 *  each triangle is split into four at its edges' midpoints, as often as it takes, without changing the shape. Far
	 *  chunks then show the biomes' surface patterns at the same scale as near ones. 0 splits nothing.
	 */
	int32 PaintCellSize = 0;

	/**
	 *  How far skirts hang into the rock from the mesh's open edges, in centimeters, or 0 for none. Where a chunk meets
	 *  a finer one, their surfaces differ a little along the shared face, and the skirts fill the cracks that leaves.
	 */
	int32 SkirtLength = 0;

	/** Lights each triangle as one flat face */
	bool bFlatShading = true;
};

/** Builds terrain chunk meshes from a FRafTerrainField with marching cubes, and paints them with biomes */
namespace RafTerrainMesher
{
	/** Triangle group of a skirt's triangles. The surface's are group 0, and meshes without skirts have no groups. */
	inline constexpr int32 SkirtGroup = 1;

	/**
	 *  Builds the chunk at Chunk with Layout, and paints it with View when Biomes isn't null. Whole centimeters keep
	 *  every sample position exact, so neighbouring chunks of one layout sample the same points on their shared faces
	 *  and meet without cracks. A chunk that's all water or all rock comes back empty, and quickly. Triangles too thin
	 *  for the collision to keep are left out, so a chunk holding only those comes back empty too. With flat shading
	 *  each triangle is lit as one flat face; either way the vertices keep the field's smooth normals, which the paint
	 *  uses. Safe to call on any thread, and the result depends only on the arguments.
	 */
	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, FIntVector Chunk, const FRafTerrainChunkLayout& Layout);

	/**
	 *  Paints a chunk's mesh, replacing any earlier paint. Each triangle gets the surface table columns of the strongest
	 *  FRafBiomeField::MaxPaintWeights surfaces at its corners (or biomes or zones, in the debug views): UV1 holds the
	 *  first two columns and UV2 the other two, the same at all three corners, and vertex color holds each corner's
	 *  weights for them. A skirt's lower corners are painted like the corners they hang from. Origin is the chunk's
	 *  lowest corner, which the mesh's vertices are relative to, and Layout the one it was built with. Changes only
	 *  UV1, UV2 and the colors, so the chunk's collision stays as it is. Safe to call on any thread. Returns a hash of
	 *  the paint.
	 */
	uint32 PaintChunk(const FRafTerrainField& Field, const FRafBiomeField& Biomes, ERafBiomeView View, const FVector& Origin, const FRafTerrainChunkLayout& Layout, UE::Geometry::FDynamicMesh3& Mesh);
}
