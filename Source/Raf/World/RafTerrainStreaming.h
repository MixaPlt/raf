#pragma once

#include "CoreMinimal.h"
#include "RafTerrainGrid.h"

class UWorld;

/** A place a machine needs terrain around */
struct FRafTerrainSource
{
	/** World position */
	FVector Location = FVector::ZeroVector;

	/** How far around it, in every direction, it needs terrain */
	double Radius = 0.0;

	/** Whether a local player sees around it; otherwise its terrain is collision only */
	bool bVisible = false;
};

/**
 *  The world generator's radii, which decide which chunks a machine wants. They stay floats, like the settings they
 *  come from, so sums such as a radius plus the margin come out exactly as they always have.
 */
struct FRafTerrainRadii
{
	/** Generation Radius: terrain is shown within it of each local player */
	float Generation = 0.0f;

	/** Detail Radius: near chunks within it of each local player, far chunks beyond */
	float Detail = 0.0f;

	/** Collision Radius: hidden, collision-only terrain within it of what a machine simulates without seeing */
	float Collision = 0.0f;

	/** Unload Margin: how much farther than its radius a chunk is kept, and a block stays near */
	float UnloadMargin = 0.0f;

	/** Returns whether Detail leaves room for far chunks */
	bool UsesFarChunks() const { return Detail < Generation; }
};

/** A near chunk the sources want */
struct FRafWantedChunk
{
	/** Distance to the nearest source that wants it */
	double Distance = TNumericLimits<double>::Max();

	/** Whether to build it when it's missing. Otherwise it's only kept, while it's within Unload Margin of a radius. */
	bool bLoad = false;

	/** Whether a local player sees it */
	bool bVisible = false;
};

/** A block a local player sees: a cube of the world one far chunk wide */
struct FRafWantedBlock
{
	/** Distance to the nearest local player */
	double Distance = TNumericLimits<double>::Max();

	/** Whether to build its far chunk when it's missing. Otherwise the block is only kept. */
	bool bLoad = false;

	/** Whether a local player is near enough for its near chunks */
	bool bNear = false;
};

/** What a machine's sources want at one streaming update */
struct FRafTerrainWants
{
	/** Near chunks, all those of the near blocks included */
	TMap<FIntVector, FRafWantedChunk> NearChunks;

	/** Blocks, while there are far chunks */
	TMap<FIntVector, FRafWantedBlock> Blocks;
};

/** Works out where a machine needs terrain, and which chunks that takes */
namespace RafTerrainStreaming
{
	/**
	 *  Lists the places this machine needs terrain around: its local players, who see out to Generation Radius, and
	 *  with collision only, on the server every other player, and on every machine every vehicle, since every machine
	 *  simulates vehicle physics. A player without a pawn counts at their view. bServer says whether this machine runs
	 *  the game.
	 */
	void GatherSources(const UWorld& World, bool bServer, const FRafTerrainRadii& Radii, TArray<FRafTerrainSource>& OutSources);

	/**
	 *  Works out which chunks and blocks Sources want. With far chunks, each local player wants the blocks within
	 *  Generation Radius, those within Detail Radius near, and all the near chunks of near blocks. Other sources want
	 *  the near chunks within their radius. Chunks and blocks up to Unload Margin farther out are wanted only to keep.
	 *  WasBlockNear says whether a block wanted its near chunks at the last update: it turns back to far only past the
	 *  margin, so moving back and forth doesn't swap it.
	 */
	void FindWanted(const FRafTerrainGrid& Grid, const FRafTerrainRadii& Radii, TConstArrayView<FRafTerrainSource> Sources,
		TFunctionRef<bool(const FIntVector& Block)> WasBlockNear, FRafTerrainWants& OutWants);

	/** Returns the distance from the chunk of Lod at Key to the nearest of Sources */
	double GetDistanceToNearest(const FRafTerrainGrid& Grid, TConstArrayView<FRafTerrainSource> Sources, const FIntVector& Key, ERafTerrainLod Lod);
}
