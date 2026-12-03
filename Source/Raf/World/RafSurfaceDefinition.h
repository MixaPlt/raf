#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RafSurfaceDefinition.generated.h"

/**
 *  One kind of ground the terrain can be covered with, such as silt, sand or basalt. Make one data asset per surface
 *  in Content/World/Biomes/Surfaces, list it in the biome library's Surfaces, and lay it down with biomes' surface rules.
 *
 *  For now a surface is a color and a roughness, the greybox look; textures come with the realistic terrain material.
 *  Gameplay can ask which surface covers a place with URafBiomeSubsystem::GetSurfaceAt.
 */
UCLASS(BlueprintType)
class URafSurfaceDefinition : public UDataAsset
{
	GENERATED_BODY()

public:

	/** Name players see, for example when they scan a sample. When empty, the asset name is shown instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface")
	FText DisplayName;

	/** Color of the surface, in linear color. Until surfaces have textures, it's all the terrain shows of it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface")
	FLinearColor Color = FLinearColor(0.25f, 0.25f, 0.25f);

	/** How rough the surface looks, from 0 (mirror-like) to 1 (fully matte) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surface", meta=(ClampMin="0", ClampMax="1"))
	float Roughness = 0.8f;

	/** Returns DisplayName, or the asset name when DisplayName is empty */
	UFUNCTION(BlueprintPure, Category="Surface")
	FText GetDisplayName() const;
};
