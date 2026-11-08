#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "RafItemDragDropOperation.generated.h"

class URafInventoryComponent;
class URafInventoryUserComponent;

/**
 *  Items being dragged out of an inventory slot. URafInventorySlotWidget starts it and, when it's dropped
 *  on another slot, asks the server to move the items. Let go outside the inventory panels, it asks the
 *  server to drop them into the world (URafHUDWidget takes drops that land on a panel but miss the slots).
 *  Nothing moves before the server agrees.
 */
UCLASS()
class URafItemDragDropOperation : public UDragDropOperation
{
	GENERATED_BODY()

public:

	/** Inventory the items come from */
	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	TObjectPtr<URafInventoryComponent> SourceInventory;

	/** Slot the items come from */
	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	int32 SourceSlot = INDEX_NONE;

	/** How many items are dragged: the whole stack, or half of it */
	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	int32 Count = 0;

	/** The dragging player's inventory user, which sends the drop request */
	UPROPERTY(BlueprintReadOnly, Category="Inventory")
	TObjectPtr<URafInventoryUserComponent> InventoryUser;

protected:

	/** Nothing took the drop, so it was let go over the world: asks the server to drop the items there. A drag Slate cancels itself, on Esc or when the window loses focus, keeps its items. */
	virtual void DragCancelled_Implementation(const FPointerEvent& PointerEvent) override;
};
