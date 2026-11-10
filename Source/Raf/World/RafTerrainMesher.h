#pragma once

#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "RafTerrainGrid.h"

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

	/** Paint version the chunk was painted for (FRafTerrainSurfaces::GetVersion), so a chunk painted before the biomes or the view changed is painted again */
	int32 PaintVersion = INDEX_NONE;

	/** Seconds the build took on its thread, painting included (see FRafTerrainChunks::BuildChunk) */
	double BuildSeconds = 0.0;
};

/** Builds terrain chunk meshes from a FRafTerrainField with marching cubes */
namespace RafTerrainMesher
{
	/**
	 *  Builds the chunk at Chunk with Layout. Whole centimeters keep every sample position exact, so neighbouring chunks
	 *  of one layout sample the same points on their shared faces and meet without cracks. A chunk that's all water or
	 *  all rock comes back empty, and quickly. Triangles too thin for the collision to keep are left out, so a chunk
	 *  holding only those comes back empty too. With flat shading each triangle is lit as one flat face; either way the
	 *  vertices keep the field's smooth normals, which the paint uses (RafTerrainPainter). Safe to call on any thread,
	 *  and the result depends only on the arguments.
	 */
	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, FIntVector Chunk, const FRafTerrainChunkLayout& Layout);
}
