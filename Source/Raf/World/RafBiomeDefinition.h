#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RafBiomeDefinition.generated.h"

class URafSurfaceDefinition;

/**
 *  One layer of a biome's surface stack. It lays Surface over whatever the layers before it left, wherever all of its
 *  limits allow. Each limit fades out over its blend instead of stopping in a hard line, so surfaces mix at the edges.
 */
USTRUCT(BlueprintType)
struct FRafSurfaceRule
{
	GENERATED_BODY()

	/** Surface this layer lays down */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule")
	TObjectPtr<URafSurfaceDefinition> Surface;

	/** How much of what's below the layer it covers where its limits allow, from 0 (none) to 1 (all) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rule", meta=(ClampMin="0", ClampMax="1"))
	float Opacity = 1.0f;

	/** Limits the layer to ground of some steepness */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slope")
	bool bLimitSlope = false;

	/** Gentlest slope the layer covers. 0° is ground facing straight up, 90° a vertical wall, 180° a ceiling. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slope", meta=(EditCondition="bLimitSlope", Units="Degrees", ClampMin="0", ClampMax="180"))
	float MinSlope = 0.0f;

	/** Steepest slope the layer covers */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slope", meta=(EditCondition="bLimitSlope", Units="Degrees", ClampMin="0", ClampMax="180"))
	float MaxSlope = 180.0f;

	/** Angle over which the layer fades out at Min Slope and Max Slope, half on each side */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Slope", meta=(EditCondition="bLimitSlope", Units="Degrees", ClampMin="0", ClampMax="90"))
	float SlopeBlend = 10.0f;

	/** Limits the layer to a range of depths below sea level */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth")
	bool bLimitDepth = false;

	/** Shallowest depth below sea level the layer covers */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth", meta=(EditCondition="bLimitDepth", Units="cm"))
	float MinDepth = 0.0f;

	/** Deepest depth below sea level the layer covers */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth", meta=(EditCondition="bLimitDepth", Units="cm"))
	float MaxDepth = 100000.0f;

	/** Height over which the layer fades out at Min Depth and Max Depth, half on each side */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Depth", meta=(EditCondition="bLimitDepth", Units="cm", ClampMin="0"))
	float DepthBlend = 1000.0f;

	/**
	 *  Limits the layer to hollows or ridges: how far the ground lies above the average ground around it (within the
	 *  biome library's Ground Shape Radius). Negative in hollows and valleys, positive on ridges and crests.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground Shape")
	bool bLimitGroundShape = false;

	/** Lowest ground shape the layer covers. Negative values reach into hollows. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground Shape", meta=(EditCondition="bLimitGroundShape", Units="cm"))
	float MinGroundShape = -500.0f;

	/** Highest ground shape the layer covers. Positive values reach onto ridges. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground Shape", meta=(EditCondition="bLimitGroundShape", Units="cm"))
	float MaxGroundShape = 500.0f;

	/** Ground shape over which the layer fades out at its minimum and maximum, half on each side */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground Shape", meta=(EditCondition="bLimitGroundShape", Units="cm", ClampMin="0"))
	float GroundShapeBlend = 50.0f;

	/** Breaks the layer into patches with 3D noise, so it covers only part of the ground it's allowed on */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patches")
	bool bPatches = false;

	/** Width of the patches */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patches", meta=(EditCondition="bPatches", Units="cm", ClampMin="50"))
	float PatchSize = 1000.0f;

	/** Roughly how much of the allowed ground the patches cover, from 0 (none) to 1 (all) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patches", meta=(EditCondition="bPatches", ClampMin="0", ClampMax="1"))
	float PatchCoverage = 0.5f;

	/** How soft the patches' edges are, from 0 (sharp) to 1 (very soft) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Patches", meta=(EditCondition="bPatches", ClampMin="0", ClampMax="1"))
	float PatchSoftness = 0.2f;
};

/**
 *  One biome, such as a kelp forest or a vent field: where it sits on the world's Temperature and Richness maps, and
 *  the surfaces that cover its ground. Make one data asset per biome in Content/World/Biomes/Biomes and list it in the depth
 *  zones of the biome library where it occurs, as a seafloor biome or a cave biome.
 */
UCLASS(BlueprintType)
class URafBiomeDefinition : public UDataAsset
{
	GENERATED_BODY()

public:

	/** Name players see. When empty, the asset name is shown instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Biome")
	FText DisplayName;

	/**
	 *  Where the biome sits on the Temperature map, from 0 (the coldest water) to 1 (the warmest). Within a depth zone,
	 *  each place takes the zone's biome whose Temperature and Richness are closest to the maps' values there.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Placement", meta=(ClampMin="0", ClampMax="1"))
	float Temperature = 0.5f;

	/** Where the biome sits on the Richness map, from 0 (barren) to 1 (teeming with life) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Placement", meta=(ClampMin="0", ClampMax="1"))
	float Richness = 0.5f;

	/** Surface under every layer: what covers the ground where no rule lays anything over it */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces")
	TObjectPtr<URafSurfaceDefinition> BaseSurface;

	/** Layers laid over the base surface in order, each over what the ones before it left */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Surfaces")
	TArray<FRafSurfaceRule> SurfaceRules;

	/** Returns DisplayName, or the asset name when DisplayName is empty */
	UFUNCTION(BlueprintPure, Category="Biome")
	FText GetDisplayName() const;
};
