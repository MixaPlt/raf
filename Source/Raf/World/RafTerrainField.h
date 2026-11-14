#pragma once

#include "CoreMinimal.h"
#include "RafTerrainCaves.h"
#include "RafTerrainSettings.h"

class FRafWorldRecipe;

/**
 *  The terrain's shape as a density field: positive inside rock, negative in air, zero on the surface. The ground
 *  height comes from layered noise, and the caves (FRafTerrainCaves) are carved through the ground: tunnels along the
 *  edges of 3D Voronoi cells, and hollow cells under a roof of rock, from just below the ground down without end.
 *
 *  Safe to use from any thread. Every value depends only on the settings, the seed and the position asked about,
 *  never on what was generated before or on thread timing, so every machine builds identical terrain. It holds the
 *  layers generated from them (GetLayers), which keep the pieces they work out for whatever needs them next, but a
 *  piece is the same whoever works it out. It uses its own seeded noise in double precision because
 *  FMath::PerlinNoise2D works in float, can't be seeded and repeats every 256 units, which an endless world would show.
 */
class FRafTerrainField
{
public:

	/** Cave distance where there are no caves */
	static constexpr double FarFromCaves = FRafTerrainCaves::FarFromCaves;

	/**
	 *  Spacing of the world-aligned grid chunks sample cave distances on, blending between its points. Tunnels are
	 *  meters wide, so this keeps their shape at a fraction of the cost of sampling every point. Far chunks, with
	 *  coarser cells, use a multiple of it (see FRafTerrainGrid::GetLayout).
	 */
	static constexpr double CaveGridStep = 200.0;

	/** The points of a box of Voronoi cells, found once so that the many cave lookups of a chunk can share them */
	using FCaveCells = FRafTerrainCaves::FCells;

	/** Builds the field from Recipe: its corrected settings and its seed */
	explicit FRafTerrainField(const FRafWorldRecipe& Recipe);

	/** Returns the height of the ground at X, Y, ignoring caves */
	double GetGroundHeight(double X, double Y) const;

	/** Finds the cells that GetCaveDistance can look at for any position from Min to Max, to pass to it */
	void GatherCaveCells(const FVector& Min, const FVector& Max, FCaveCells& OutCells) const { Caves.GatherCells(Min, Max, OutCells); }

	/**
	 *  Returns how far Position is from the nearest cave wall: negative inside a tunnel or a hollow cell, positive in rock, and
	 *  FarFromCaves where there are no caves. GroundHeight must be GetGroundHeight at Position's X and Y. Exact but
	 *  slow, so chunks sample it on a grid of CaveGridStep (see RafTerrainMesher). Cells, from GatherCaveCells for a box
	 *  around Position, saves finding the cell points again; the result is the same with or without it.
	 */
	double GetCaveDistance(const FVector& Position, double GroundHeight, const FCaveCells* Cells = nullptr) const { return Caves.GetDistance(Position, GroundHeight, Cells); }

	/** Returns the density at Position from the ground height at its X and Y (GetGroundHeight) and its cave distance */
	double GetDensity(const FVector& Position, double GroundHeight, double CaveDistance) const;

	/** Returns the seed the field was built with */
	int32 GetSeed() const { return Seed; }

	/** Returns the settings the field was built with: the recipe's, corrected */
	const FRafTerrainSettings& GetSettings() const { return Settings; }

	/**
	 *  Returns the layers made from the field's settings and seed, earliest first, for raf.World.Layers and
	 *  raf.World.Verify. A layer reads only the layers before it, so they're checked in this order.
	 */
	TArray<const IRafWorldLayer*, TInlineAllocator<4>> GetLayers() const { return { &Caves.GetSites() }; }

private:

	/** Returns the seed that every noise layer's seed is derived from */
	static uint64 GetBaseSeed(int32 InSeed);

	/** The recipe's settings, corrected */
	FRafTerrainSettings Settings;

	/** Seed the field was built with */
	int32 Seed = 0;

	/** Seeds of the ground's noise layers, derived from Seed */
	uint64 HillSeed = 0;
	uint64 MountainSeed = 0;
	uint64 MountainMaskSeed = 0;

	/** The caves carved through the ground. Built after Settings, from the corrected settings. */
	FRafTerrainCaves Caves;
};
