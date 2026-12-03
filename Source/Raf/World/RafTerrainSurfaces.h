#pragma once

#include "CoreMinimal.h"
#include "RafBiomeField.h"
#include "RafTerrainSurfaces.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class URafBiomeLibrary;
class UTexture2D;

/**
 *  How the biomes reach the terrain: the Biome Library compiled for the world's seed, the surface table made from it,
 *  the instance of the terrain material that reads the table, and what chunks are painted with. ARafWorldGenerator
 *  holds one. The material reads the table through its parameters SurfaceTable and SurfaceTableWidth, which are an
 *  API between this code and the asset, like reflected names.
 */
USTRUCT()
struct FRafTerrainSurfaces
{
	GENERATED_BODY()

	/** Name of the terrain material's texture parameter that gets the surface table */
	static const FName SurfaceTableParameterName;

	/** Name of the terrain material's scalar parameter that gets the surface table's width, in columns */
	static const FName SurfaceTableWidthParameterName;

	/**
	 *  Compiles Library for Seed, makes the surface table and an instance of TerrainMaterial that reads it, and sets
	 *  OutAssets to the assets the compiled biomes refer to. Without a library there are no biomes. Either way, chunks
	 *  painted before need painting again. Owner is the material instance's outer, and names the warnings.
	 */
	void Build(const URafBiomeLibrary* Library, int32 Seed, UMaterialInterface* TerrainMaterial, UObject& Owner, FRafBiomeAssets& OutAssets);

	/** Drops the compiled biomes, for when the world generator stops */
	void Reset();

	/** Picks up the view raf.World.BiomeView asks for, and returns whether that changed what chunks are painted with */
	bool UpdateView();

	/** Returns the compiled biomes, or null without a Biome Library or before Build */
	TSharedPtr<const FRafBiomeField> GetField() const { return Field; }

	/** Returns what chunks are painted with: the surfaces, or a debug view */
	ERafBiomeView GetView() const { return View; }

	/** Returns a number that goes up whenever the biomes or the view change, so chunks painted before can tell */
	int32 GetVersion() const { return Version; }

	/** Returns the material chunks use: the instance with the surface table, or else TerrainMaterial */
	UMaterialInterface* GetMaterial(UMaterialInterface* TerrainMaterial) const;

private:

	/** The compiled biomes; null without a Biome Library */
	TSharedPtr<const FRafBiomeField> Field;

	/** The surface table the terrain material reads, made from Field */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SurfaceTable;

	/** Terrain Material with the surface table set, which every chunk uses */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MaterialInstance;

	/** What chunks are painted with: the surfaces, or a debug view */
	ERafBiomeView View = ERafBiomeView::Surfaces;

	/** Goes up whenever the biomes or the view change */
	int32 Version = 0;
};
