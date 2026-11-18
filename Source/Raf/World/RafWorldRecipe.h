#pragma once

#include "CoreMinimal.h"
#include "RafTerrainGrid.h"
#include "RafTerrainSettings.h"

/**
 *  Everything a world's terrain is generated from, apart from the biomes: the generator's version, the seed, the terrain
 *  settings with whatever contradicts itself corrected, and the chunk and cell sizes. The world generator makes one when
 *  the seed is known and builds the terrain field, and through it every layer, from it. Chunk builds take their layout
 *  from the generator's grid, the one the recipe copies its chunk and cell sizes from so that its hash covers them, so a
 *  recipe that comes from anywhere else, such as a save, must set the grid too. Immutable once made.
 *
 *  Every machine must have the same recipe to build the same terrain. Only the seed replicates (the user's call), so each
 *  machine logs the recipe's hash when it starts generating, and raf.World.HashArea logs it with its results. The biomes,
 *  which only paint the terrain, are left out, and so is Flat Shading, which only lights it and may differ between
 *  machines.
 */
class FRafWorldRecipe
{
public:

	/**
	 *  Goes up whenever a code change gives other terrain for the same settings and seed, so the recipes from before and
	 *  after differ. 1: the terrain of 2026-11-14. 2: caves measured from the exact cave graph, with edge erasing
	 *  (2026-11-16). 3: pockets carved for megastructure rooms (2026-11-17). 4: each room's whole cave cell hollow, and
	 *  rooms kept clear of their hall's ceiling (2026-11-18).
	 */
	static constexpr int32 GeneratorVersion = 4;

	/** An empty recipe, before the seed is known */
	FRafWorldRecipe() = default;

	/** Makes the recipe of a world with InSeed and InTerrain, corrected, and Grid's chunk and cell sizes */
	FRafWorldRecipe(int32 InSeed, const FRafTerrainSettings& InTerrain, const FRafTerrainGrid& Grid);

	/** Returns the world seed */
	int32 GetSeed() const { return Seed; }

	/** Returns the terrain settings, corrected: what the field and its layers are built from */
	const FRafTerrainSettings& GetTerrain() const { return Terrain; }

	/** Returns the width of a near chunk, in centimeters, as the grid rounded it */
	int32 GetChunkSize() const { return ChunkSize; }

	/** Returns the size of a near chunk's cells, in centimeters */
	int32 GetCellSize() const { return CellSize; }

	/**
	 *  Returns a hash of the recipe, folded field by field in a fixed order, so it's the same on every machine whose
	 *  recipe is the same. It leaves out the seed, which the log shows on its own, so worlds made with the same settings
	 *  share it. The terrain settings are read by reflection, so new settings count without code changes: numbers and
	 *  enums as their bytes wherever they sit (in structs, containers, optionals, instanced structs and instanced
	 *  subobjects), names and paths in lower case without PIE's prefix, and editor-only, transient and deprecated
	 *  properties not at all.
	 */
	uint32 GetHash() const { return Hash; }

private:

	/**
	 *  Returns InTerrain with every setting within what generation can work with, which for several settings is looser
	 *  than the details panel's limits, and with no minimum above its maximum
	 */
	static FRafTerrainSettings CorrectTerrain(const FRafTerrainSettings& InTerrain);

	/** Works out GetHash's value */
	uint32 MakeHash() const;

	/** The world seed */
	int32 Seed = 0;

	/** The terrain settings, corrected */
	FRafTerrainSettings Terrain;

	/** Width of a near chunk and size of its cells, in centimeters */
	int32 ChunkSize = 0;
	int32 CellSize = 0;

	/** Hash of everything above but the seed */
	uint32 Hash = 0;
};
