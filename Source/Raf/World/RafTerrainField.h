#pragma once

#include "CoreMinimal.h"
#include "RafTerrainCaves.h"
#include "RafTerrainSettings.h"

/**
 *  The terrain's shape as a density field: positive inside rock, negative in air, zero on the surface. The ground
 *  height comes from layered noise, and the caves (FRafTerrainCaves) are carved through the ground: tunnels along the
 *  edges of 3D Voronoi cells, and hollow cells under a roof of rock, from just below the ground down without end.
 *
 *  Immutable after construction and safe to use from any thread. Every value depends only on the settings, the
 *  seed and the position asked about, never on what was generated before or on thread timing, so every machine
 *  builds identical terrain. It uses its own seeded noise in double precision because FMath::PerlinNoise2D works
 *  in float, can't be seeded and repeats every 256 units, which an endless world would show.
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

	/** Builds the field for Seed. Settings that contradict each other, such as a minimum above a maximum, are corrected. */
	FRafTerrainField(const FRafTerrainSettings& InSettings, int32 InSeed);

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

	/** Returns the settings the field was built with, after corrections */
	const FRafTerrainSettings& GetSettings() const { return Settings; }

private:

	/** Returns InSettings with what the details panel's limits would allow, and with no minimum above its maximum */
	static FRafTerrainSettings CorrectSettings(const FRafTerrainSettings& InSettings);

	/** Returns the seed that every noise layer's seed is derived from */
	static uint64 GetBaseSeed(int32 InSeed);

	/** Settings after corrections */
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
