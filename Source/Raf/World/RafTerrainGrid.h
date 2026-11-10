#pragma once

#include "CoreMinimal.h"

/** A level of detail of the terrain's chunks */
enum class ERafTerrainLod : uint8
{
	/** Full detail, with collision and a name every machine agrees on */
	Near,
	/** Past Detail Radius: FRafTerrainGrid::FarScale near chunks wide, with cells as many times bigger, and only drawn */
	Far
};

/** How one level of detail builds its chunks. Machines that compare a chunk's hash must build it with the same layout. */
struct FRafTerrainChunkLayout
{
	/** Triangle group of a skirt's triangles. The surface's are group 0, and meshes without skirts have no groups. */
	static constexpr int32 SkirtGroup = 1;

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

/** The coordinates of the near chunks in one block */
using FRafNearChunksOfBlock = TArray<FIntVector, TInlineAllocator<8>>;

/**
 *  How the world is cut into chunks at each level of detail. Chunk coordinates count chunk widths from the world
 *  origin, so the chunk at (X, Y, Z) reaches from X to X + 1 chunk widths along X, and likewise along Y and Z. A far
 *  chunk is FarScale near chunks wide, and the cube it covers is a block, which holds FarScale cubed near chunks. The sizes
 *  must be the same on every machine, so that every machine has the same chunks under the same names.
 */
struct FRafTerrainGrid
{
	/** How many near chunks a far chunk spans along each side, and how many times bigger its cells are */
	static constexpr int32 FarScale = 2;

	/** Width of a near chunk in centimeters, a multiple of CellSize. 0 until the world generator starts playing. */
	int32 ChunkSize = 0;

	/** Size of a near chunk's cells in centimeters. 0 until the world generator starts playing. */
	int32 CellSize = 0;

	/** Whether chunks light each triangle as one flat face */
	bool bFlatShading = true;

	FRafTerrainGrid() = default;

	/** Uses InCellSize, at least 1 cm, and InChunkSize rounded down to a multiple of it, at least one cell */
	FRafTerrainGrid(int32 InChunkSize, int32 InCellSize, bool bInFlatShading);

	/** Returns how many near chunks wide a chunk of Lod is */
	static int32 GetScale(ERafTerrainLod Lod) { return Lod == ERafTerrainLod::Far ? FarScale : 1; }

	/** Returns the width of a chunk of Lod, in centimeters */
	double GetChunkWidth(ERafTerrainLod Lod) const { return static_cast<double>(ChunkSize) * GetScale(Lod); }

	/** Returns the coordinates of the chunk of Lod that holds Location */
	FIntVector GetChunkAt(const FVector& Location, ERafTerrainLod Lod = ERafTerrainLod::Near) const;

	/** Returns the world position of the lowest corner of the chunk of Lod at Key */
	FVector GetChunkOrigin(const FIntVector& Key, ERafTerrainLod Lod = ERafTerrainLod::Near) const;

	/** Returns the distance from Location to the nearest point of the chunk of Lod at Key */
	double GetDistanceToChunk(const FVector& Location, const FIntVector& Key, ERafTerrainLod Lod = ERafTerrainLod::Near) const;

	/** Returns how chunks of Lod are built */
	FRafTerrainChunkLayout GetLayout(ERafTerrainLod Lod) const;

	/** Returns the coordinates of the block that holds the near chunk at NearChunk, which are its far chunk's */
	static FIntVector GetBlockOf(const FIntVector& NearChunk);

	/** Returns the coordinates of the near chunks in the block at Block */
	static FRafNearChunksOfBlock GetNearChunksOf(const FIntVector& Block);
};
