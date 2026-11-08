#pragma once

#include "CoreMinimal.h"
#include "RafItemStack.generated.h"

class URafItemDefinition;

/**
 *  Some number of one kind of item, such as the contents of an inventory slot or a drop.
 *  Empty when Item is null or Count is 0. Inventories store empty slots as {null, 0}.
 */
USTRUCT(BlueprintType)
struct FRafItemStack
{
	GENERATED_BODY()

	/** Kind of item. Saved with the world as the item asset's path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Item")
	TObjectPtr<URafItemDefinition> Item = nullptr;

	/** How many */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Item", meta=(ClampMin="0", UIMin="0"))
	int32 Count = 0;

	FRafItemStack() = default;

	FRafItemStack(URafItemDefinition* InItem, int32 InCount)
		: Item(InItem)
		, Count(InCount)
	{
	}

	/** Returns true when there's nothing here */
	bool IsEmpty() const { return Item == nullptr || Count <= 0; }

	/** Returns how many of this item fit in one slot, or 0 when the stack is empty */
	int32 GetMaxStackSize() const;

	/** Returns a readable description such as "Rope x5", for logs and debug text */
	FString ToString() const;

	bool operator==(const FRafItemStack& Other) const { return Item == Other.Item && Count == Other.Count; }
	bool operator!=(const FRafItemStack& Other) const { return !(*this == Other); }
};
