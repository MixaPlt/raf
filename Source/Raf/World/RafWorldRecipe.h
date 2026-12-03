#pragma once

#include "CoreMinimal.h"
#include "RafTerrainGrid.h"
#include "RafTerrainSettings.h"

class FRafBiomeField;
class URafBiomeLibrary;
struct FRafBiomeAssets;

/**
 *  Everything a world's terrain is generated from: the generator's version, the seed, the terrain settings with whatever
 *  contradicts itself corrected, the chunk and cell sizes, and the biomes compiled for the seed (WithBiomes). The world
 *  generator makes one when the seed is known and builds the terrain field, and through it every layer, from it. Chunk
 *  builds take their layout from the generator's grid, the one the recipe copies its chunk and cell sizes from so that its
 *  hash covers them, so a recipe that comes from anywhere else, such as a save, must set the grid too. Immutable once made.
 *
 *  Every machine must have the same recipe to build the same terrain. Only the seed replicates (the user's call), so each
 *  machine logs the recipe's two hashes when it starts generating, and raf.World.HashArea logs them with its results: the
 *  terrain's, and the biomes', which only paint the terrain. Flat Shading is left out of both, since it only lights the
 *  terrain and may differ between machines.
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

	/** Makes the recipe of a world with InSeed and InTerrain, corrected, and Grid's chunk and cell sizes, without biomes */
	FRafWorldRecipe(int32 InSeed, const FRafTerrainSettings& InTerrain, const FRafTerrainGrid& Grid);

	/**
	 *  Returns this recipe with Library compiled for its seed, or without biomes when Library is null, and the same
	 *  terrain and grid. OutAssets gets the assets the compiled biomes refer to by index. Problems with the library are
	 *  logged to LogRaf. Game thread only, since it reads the assets.
	 */
	FRafWorldRecipe WithBiomes(const URafBiomeLibrary* Library, FRafBiomeAssets& OutAssets) const;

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

	/** Returns the biomes compiled for the seed, or null without a Biome Library */
	const TSharedPtr<const FRafBiomeField>& GetBiomes() const { return Biomes; }

	/**
	 *  Returns a hash of the biomes' sources, beside GetHash's: the generator's version, the Biome Library and every data
	 *  asset it names, such as biomes and surfaces, read by reflection as the terrain settings are, each asset once after
	 *  its path. It leaves out the seed, and text such as display names, which are for players and get localized. 0
	 *  without biomes.
	 */
	uint32 GetBiomeHash() const { return BiomeHash; }

private:

	/**
	 *  Returns InTerrain with every setting within what generation can work with, which for several settings is looser
	 *  than the details panel's limits, and with no minimum above its maximum
	 */
	static FRafTerrainSettings CorrectTerrain(const FRafTerrainSettings& InTerrain);

	/** Works out GetHash's value */
	uint32 MakeHash() const;

	/** Works out GetBiomeHash's value for Library */
	static uint32 MakeBiomeHash(const URafBiomeLibrary& Library);

	/** The world seed */
	int32 Seed = 0;

	/** The terrain settings, corrected */
	FRafTerrainSettings Terrain;

	/** Width of a near chunk and size of its cells, in centimeters */
	int32 ChunkSize = 0;
	int32 CellSize = 0;

	/** Hash of everything above but the seed */
	uint32 Hash = 0;

	/** The biomes compiled for the seed, or null without a Biome Library */
	TSharedPtr<const FRafBiomeField> Biomes;

	/** Hash of the biomes' sources, or 0 without biomes */
	uint32 BiomeHash = 0;
};
