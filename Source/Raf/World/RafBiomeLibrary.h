#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RafBiomeLibrary.generated.h"

class URafBiomeDefinition;
class URafSurfaceDefinition;

/** One depth zone: a layer of the ocean that holds everywhere, such as the shallows or the abyss, and the biomes found in it */
USTRUCT(BlueprintType)
struct FRafDepthZone
{
	GENERATED_BODY()

	/** Name shown in debug text, such as Twilight. When empty, the zone's number is shown. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone")
	FText DisplayName;

	/** Depth below sea level where the zone begins. The first zone begins at the sea surface, whatever this says. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone", meta=(Units="cm", ClampMin="0"))
	float TopDepth = 0.0f;

	/** How far the zone's top border rises above and sinks below Top Depth from place to place, so it isn't a flat plane */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone", meta=(Units="cm", ClampMin="0"))
	float BorderWobble = 1000.0f;

	/** Height over which the zone blends into the one above it, half on each side of its top border */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone", meta=(Units="cm", ClampMin="0"))
	float BorderBlend = 1000.0f;

	/** Biomes of the open seafloor in this zone. At each place the Temperature and Richness maps pick one of them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone")
	TArray<TObjectPtr<URafBiomeDefinition>> Biomes;

	/** Biomes of the caves in this zone, picked by the maps in the same way. When empty, caves take the seafloor biomes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Zone")
	TArray<TObjectPtr<URafBiomeDefinition>> CaveBiomes;
};

/**
 *  Everything that decides a world's biomes: sea level, the depth zones and their biomes, the Temperature and Richness
 *  maps that pick a biome within a zone, caves, and the surfaces. ARafWorldGenerator's Biome Library points at one,
 *  Content/World/Biomes/DA_BiomeLibrary. Every machine builds the same biomes from it and the world seed, so like the
 *  terrain settings it must be the same on every machine.
 */
UCLASS(BlueprintType)
class URafBiomeLibrary : public UDataAsset
{
	GENERATED_BODY()

public:

	/** Height of the sea surface. Depth is measured down from it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth", meta=(Units="cm"))
	float SeaLevel = 30000.0f;

	/** Width of the stretches over which a zone border rises and sinks */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth", meta=(Units="cm", ClampMin="1000"))
	float BorderWobbleSize = 50000.0f;

	/** The depth zones, from the surface down. They're sorted by Top Depth at play start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth")
	TArray<FRafDepthZone> Zones;

	/** Width of the stretches of warmer or colder, richer or more barren water on the Temperature and Richness maps */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Maps", meta=(Units="cm", ClampMin="1000"))
	float MapSize = 200000.0f;

	/** How far the maps reach toward 0 and 1. Higher values make the biomes at the maps' extremes more common. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Maps", meta=(ClampMin="0.1", ClampMax="5"))
	float MapContrast = 1.2f;

	/** Roughly how wide the blend between two neighbouring biomes is */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Maps", meta=(Units="cm", ClampMin="0"))
	float BiomeBorderWidth = 3000.0f;

	/** How far below the ground around it a point must be to count as inside a cave */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveDepth = 300.0f;

	/** Depth over which a cave mouth blends from the seafloor's biome into the cave's */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveBlend = 300.0f;

	/** Distance around a point that its ground is compared with, for surface rules that look for hollows and ridges */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces", meta=(Units="cm", ClampMin="100"))
	float GroundShapeRadius = 800.0f;

	/**
	 *  Every surface the biomes use. The order will decide each surface's slice in the terrain's texture arrays.
	 *  Surfaces the biomes use that aren't listed are added after these, with a warning in the log.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces")
	TArray<TObjectPtr<URafSurfaceDefinition>> Surfaces;
};
