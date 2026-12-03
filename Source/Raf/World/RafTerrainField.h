#pragma once

#include "CoreMinimal.h"
#include "RafTerrainCaves.h"
#include "RafTerrainSettings.h"

class FRafBiomeField;
class FRafWorldRecipe;

/**
 *  The terrain's shape as a density field: positive inside rock, negative in air, zero on the surface. The ground
 *  height comes from layered noise, and the caves (FRafTerrainCaves) are carved through the ground: tunnels along the
 *  edges of 3D Voronoi cells, and hollow cells under a roof of rock, from just below the ground down without end. It
 *  also hands out the biomes compiled with its recipe, which paint the terrain (GetBiomes).
 *
 *  Safe to use from any thread. Every value depends only on the settings, the seed and the position asked about,
 *  never on what was generated before or on thread timing, so every machine builds identical terrain. It holds the
 *  layers generated from them (GetLayers), which keep the pieces they work out for whatever needs them next, but a
 *  piece is the same whoever works it out. Like the ground, the biomes keep no pieces, so they aren't a layer there. It
 *  uses its own seeded noise in double precision because FMath::PerlinNoise2D works in float, can't be seeded and repeats
 *  every 256 units, which an endless world would show.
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

	/** The exact cave graph near a box, found once so that the many lookups of GetCaveDistance in it can share it */
	using FCaveGraphCells = FRafTerrainCaves::FGraphCells;

	/** Builds the field from Recipe: its corrected settings and its seed */
	explicit FRafTerrainField(const FRafWorldRecipe& Recipe);

	/** Returns the height of the ground at X, Y, ignoring caves */
	double GetGroundHeight(double X, double Y) const;

	/** Finds the cave graph that GetCaveDistance can look at for any position from Min to Max, to pass to it (see FRafTerrainCaves::GatherGraph) */
	void GatherCaveGraph(const FVector& Min, const FVector& Max, FCaveGraphCells& OutGraph) const { Caves.GatherGraph(Min, Max, OutGraph); }

	/** Sets OutGraph to the part of Whole that lookups from Min to Max can need, without reading the layers (see FRafTerrainCaves::FilterGraph) */
	void FilterCaveGraph(const FCaveGraphCells& Whole, const FVector& Min, const FVector& Max, FCaveGraphCells& OutGraph) const { Caves.FilterGraph(Whole, Min, Max, OutGraph); }

	/**
	 *  Returns how far Position is from the nearest cave wall: negative inside a tunnel or a hollow cell, positive in rock, and
	 *  FarFromCaves outside the band the caves lie in, with caves off, or when Graph wasn't gathered. GroundHeight must be
	 *  GetGroundHeight at Position's X and Y, and Graph must come from GatherCaveGraph or FilterCaveGraph for a box that
	 *  holds Position; the value doesn't depend on which box. Exact but slow, so chunks sample it on a grid of
	 *  CaveGridStep (see RafTerrainMesher).
	 */
	double GetCaveDistance(const FVector& Position, double GroundHeight, const FCaveGraphCells& Graph, ERafCaveTerm* OutTerm = nullptr) const { return Caves.GetDistance(Position, GroundHeight, Graph, OutTerm); }

	/** Returns the caves, for tools that read their layers or the bend */
	const FRafTerrainCaves& GetCaves() const { return Caves; }

	/** Returns the density at Position from the ground height at its X and Y (GetGroundHeight) and its cave distance */
	double GetDensity(const FVector& Position, double GroundHeight, double CaveDistance) const;

	/** Returns the seed the field was built with */
	int32 GetSeed() const { return Seed; }

	/** Returns the settings the field was built with: the recipe's, corrected */
	const FRafTerrainSettings& GetSettings() const { return Settings; }

	/** Returns the biomes compiled with the recipe, which paint the terrain, or null without a Biome Library */
	const TSharedPtr<const FRafBiomeField>& GetBiomes() const { return Biomes; }

	/**
	 *  Returns the layers made from the field's settings and seed, earliest first, for raf.World.Layers and
	 *  raf.World.Verify. A layer reads only the layers before it, so they're checked in this order.
	 */
	TArray<const IRafWorldLayer*, TInlineAllocator<4>> GetLayers() const { return { &Caves.GetMegastructures(), &Caves.GetSites(), &Caves.GetCells(), &Caves.GetGraph() }; }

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

	/**
	 *  The caves carved through the ground, with the megastructures in them. Built after Settings, from the corrected
	 *  settings. The ground's seeds are set in the constructor's body, after this is built, so the megastructure plan
	 *  asks for the ground's height only once a region is built, never while the field is being made.
	 */
	FRafTerrainCaves Caves;

	/** The recipe's biomes, or null */
	TSharedPtr<const FRafBiomeField> Biomes;
};
