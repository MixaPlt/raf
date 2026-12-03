#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RafBiomeField.h"
#include "RafBiomeSubsystem.generated.h"

class FRafTerrainField;
class URafBiomeDefinition;
class URafSurfaceDefinition;

/**
 *  Answers which depth zone, biome and surface a place has, for gameplay such as scanning samples or a depth gauge,
 *  and draws raf.World.DebugBiomes. The world generator hands it the terrain field, with its biomes, once it knows the seed.
 *  The answers depend only on the seed and the biome library, so every machine gives the same ones, and the server can
 *  check what a client claims about a place.
 */
UCLASS()
class URafBiomeSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:

	/** Returns the biome subsystem of WorldContext's world, or null */
	static URafBiomeSubsystem* Get(const UObject* WorldContext);

	/** Returns the view raf.World.BiomeView asks for. Always the surfaces in shipping builds. */
	static ERafBiomeView GetRequestedView();

	/**
	 *  Called by the world generator with the terrain field, whose biomes answer the questions, and the assets they refer
	 *  to, and with null when it stops. InCellSize is the terrain's cell size.
	 */
	void SetFields(TSharedPtr<const FRafTerrainField> InTerrain, const FRafBiomeAssets& InAssets, int32 InCellSize);

	/** Returns the compiled biomes, or null when the world has none */
	TSharedPtr<const FRafBiomeField> GetBiomeField() const { return Biomes; }

	/** Fills OutPoint for a place. Normal is the ground's normal there, or straight up in open water. Returns false when the world has no biomes. */
	bool MakePoint(const FVector& Location, const FVector& Normal, FRafBiomePoint& OutPoint) const;

	/** Returns true once the world has biomes: a world generator with a Biome Library and a seed */
	UFUNCTION(BlueprintPure, Category="Biomes")
	bool HasBiomes() const;

	/** Returns how far below sea level Location is: negative above the sea, and 0 when the world has no biomes */
	UFUNCTION(BlueprintPure, Category="Biomes", meta=(ReturnDisplayName="Depth"))
	float GetDepth(const FVector& Location) const;

	/** Returns the biome that covers most of Location, in open water or on the ground, or null */
	UFUNCTION(BlueprintPure, Category="Biomes")
	URafBiomeDefinition* GetBiomeAt(const FVector& Location) const;

	/** Returns the surface that covers most of the terrain at Location, where the ground faces along Normal (a hit's Impact Normal), or null */
	UFUNCTION(BlueprintPure, Category="Biomes")
	URafSurfaceDefinition* GetSurfaceAt(const FVector& Location, const FVector& Normal) const;

	/** Returns the name of the depth zone Location is mostly in, or empty text */
	UFUNCTION(BlueprintPure, Category="Biomes")
	FText GetDepthZoneNameAt(const FVector& Location) const;

	//~ Begin UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	//~ End UTickableWorldSubsystem

protected:

	/** Only game and PIE worlds have biomes */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:

	/** Shows the depth, zone, map values, biomes and surfaces at the local players' views, for raf.World.DebugBiomes */
	void DrawDebug() const;

	/** Terrain of the world; null until the generator has a seed */
	TSharedPtr<const FRafTerrainField> Terrain;

	/** Compiled biomes; null without a biome library */
	TSharedPtr<const FRafBiomeField> Biomes;

	/** Surfaces, by the biome field's surface index */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URafSurfaceDefinition>> SurfaceAssets;

	/** Biomes, by the biome field's biome index */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URafBiomeDefinition>> BiomeAssets;

	/** Depth zone names, by zone index */
	TArray<FText> ZoneNames;

	/** Cell size of the terrain, whose grid ground shapes are measured on */
	int32 CellSize = 100;
};
