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

	/** The surface, relative to Origin, with normals and UVs. Empty when the chunk is all water or all rock, or holds only slivers too thin to collide with. */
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

/** Builds terrain chunk meshes from a FRafTerrainField with marching cubes, and paints them with biomes */
namespace RafTerrainMesher
{
	/**
	 *  Builds the chunk at Chunk, and paints it with View when Biomes isn't null. ChunkSize and CellSize are in
	 *  centimeters, and ChunkSize must be a multiple of CellSize. Whole numbers keep every sample position exact, so
	 *  neighbouring chunks sample the same points on their shared faces and meet without cracks. A chunk that's all
	 *  water or all rock comes back empty, and quickly. Triangles too thin for the collision to keep are left out, so a
	 *  chunk holding only those comes back empty too. With bFlatShading each triangle is lit as one flat face; either
	 *  way the vertices keep the field's smooth normals, which the paint uses. Safe to call on any thread, and the
	 *  result depends only on the arguments.
	 */
	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, FIntVector Chunk, int32 ChunkSize, int32 CellSize, bool bFlatShading);

	/**
	 *  Paints a chunk's mesh, replacing any earlier paint. Each triangle gets the surface table columns of the strongest
	 *  FRafBiomeField::MaxPaintWeights surfaces at its corners (or biomes or zones, in the debug views): UV1 holds the
	 *  first two columns and UV2 the other two, the same at all three corners, and vertex color holds each corner's
	 *  weights for them. Origin is the chunk's lowest corner, which the mesh's vertices are relative to. Changes only UV1, UV2
	 *  and the colors, so the chunk's collision stays as it is. Safe to call on any thread. Returns a hash of the paint.
	 */
	uint32 PaintChunk(const FRafTerrainField& Field, const FRafBiomeField& Biomes, ERafBiomeView View, const FVector& Origin, int32 ChunkSize, int32 CellSize, UE::Geometry::FDynamicMesh3& Mesh);
}
