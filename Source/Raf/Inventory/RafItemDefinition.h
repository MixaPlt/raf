#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RafItemDefinition.generated.h"

class UStaticMesh;
class UTexture2D;

/**
 *  One kind of item, such as stone or rope. Make one data asset per item in Content/Inventory/Items.
 *
 *  Inventory slots and drops point at these assets directly, and those references replicate.
 *  The Asset Manager scans them as the RafItem primary asset type (Config/DefaultGame.ini), so
 *  packaged builds include items that only code hands out.
 */
UCLASS(BlueprintType)
class URafItemDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** Primary asset type of item definitions. Must match the entry in Config/DefaultGame.ini. */
	static const FPrimaryAssetType PrimaryAssetType;

	/** Name players see. When empty, the asset name is shown instead. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item")
	FText DisplayName;

	/** Longer text, for tooltips */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item", meta=(MultiLine="true"))
	FText Description;

	/** Picture shown in inventory slots */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item")
	TObjectPtr<UTexture2D> Icon;

	/** How many of this item fit in one inventory slot */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item", meta=(ClampMin="1", UIMin="1"))
	int32 MaxStackSize = 1;

	/** Mesh of the item when it lies in the world. Needs simple collision, because drops simulate physics. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Drop")
	TObjectPtr<UStaticMesh> DropMesh;

	/** Scale applied to DropMesh, for placeholder meshes that are the wrong size */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Item|Drop", meta=(ClampMin="0.01", UIMin="0.01"))
	FVector DropMeshScale = FVector::OneVector;

	/** Returns DisplayName, or the asset name when DisplayName is empty */
	UFUNCTION(BlueprintPure, Category="Item")
	FText GetDisplayName() const;

	/** Returns MaxStackSize, never less than 1 */
	UFUNCTION(BlueprintPure, Category="Item")
	int32 GetMaxStackSize() const { return FMath::Max(1, MaxStackSize); }

	/** Identifies the asset as RafItem:<asset name> */
	virtual FPrimaryAssetId GetPrimaryAssetId() const override;
};
