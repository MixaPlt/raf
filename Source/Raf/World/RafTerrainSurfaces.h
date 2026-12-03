#pragma once

#include "CoreMinimal.h"
#include "RafBiomeField.h"
#include "RafTerrainSurfaces.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;

/**
 *  How the biomes reach the terrain material: the surface table made from the biomes the recipe compiled, the instance
 *  of the terrain material that reads the table, and what chunks are painted with. ARafWorldGenerator holds one. The
 *  material reads the table through its parameters SurfaceTable and SurfaceTableWidth, which are an API between this
 *  code and the asset, like reflected names.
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
	 *  Makes the surface table from Biomes and an instance of TerrainMaterial that reads it. Without biomes there's
	 *  nothing to make. Either way, chunks painted before need painting again. Owner is the material instance's outer,
	 *  and names the warnings.
	 */
	void Build(const FRafBiomeField* Biomes, UMaterialInterface* TerrainMaterial, UObject& Owner);

	/** Forgets the biomes, for when the world generator stops */
	void Reset();

	/** Picks up the view raf.World.BiomeView asks for, and returns whether that changed what chunks are painted with */
	bool UpdateView();

	/** Returns what chunks are painted with: the surfaces, or a debug view */
	ERafBiomeView GetView() const { return View; }

	/** Returns a number that goes up whenever the biomes or the view change, so chunks painted before can tell */
	int32 GetVersion() const { return Version; }

	/** Returns the material chunks use: the instance with the surface table, or else TerrainMaterial */
	UMaterialInterface* GetMaterial(UMaterialInterface* TerrainMaterial) const;

private:

	/** Whether the last Build had biomes */
	bool bHasBiomes = false;

	/** The surface table the terrain material reads, made from the biomes */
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
