#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "InputCoreTypes.h"
#include "RafItemStack.h"
#include "RafInventorySlotWidget.generated.h"

class UDragDropOperation;
class UImage;
class UTextBlock;
class UWidget;
class URafInventoryComponent;
class URafInventoryUserComponent;

/**
 *  One inventory slot: the item's icon, its count for items that stack, a hover highlight, and a tooltip
 *  with the item's name and description. URafInventoryGridWidget creates one per slot.
 *
 *  With the inventory screen open (the cursor shows), players can:
 *  - drag with the left mouse button to carry the whole stack, or with the right button to carry half,
 *    rounded up;
 *  - drop on another slot to move, split, merge or swap (a swap only takes a whole stack);
 *  - let go outside the inventory panels to drop the carried items into the world (URafItemDragDropOperation);
 *  - Shift+click to send the whole stack to the other side (URafInventoryUserComponent::RequestQuickMoveItem).
 *  Every change is a request through the pawn's URafInventoryUserComponent. The server checks it, and the
 *  slots update when the result replicates.
 *
 *  Make a Widget Blueprint from it with an Image named ItemIcon and a TextBlock named CountText. A widget
 *  named HighlightBorder, if there is one, shows while the mouse or a dragged stack is over the slot, and on
 *  the slot a drag started from until the drag ends. A widget named SlotBackground, if there is one, is hidden
 *  in the drag visual, so only the item follows the cursor.
 */
UCLASS(abstract)
class URafInventorySlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Shows slot InSlotIndex of InInventory. Grids call it when they create or reuse the slot. */
	void SetSlot(URafInventoryComponent* InInventory, int32 InSlotIndex);

	/** Shows Stack without tying the slot to an inventory, for drag visuals and previews */
	void ShowStack(const FRafItemStack& Stack);

	/** Reads the slot again and updates the icon, count and tooltip */
	UFUNCTION(BlueprintCallable, Category="Inventory Slot")
	void Refresh();

	/** Returns the inventory this slot shows, or null */
	UFUNCTION(BlueprintPure, Category="Inventory Slot")
	URafInventoryComponent* GetInventory() const;

	/** Returns the index of the slot this widget shows, or INDEX_NONE */
	UFUNCTION(BlueprintPure, Category="Inventory Slot")
	int32 GetSlotIndex() const { return SlotIndex; }

protected:

	/** Picture of the item. Hidden when the slot is empty or the item has no icon. */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Slot", meta=(BindWidget))
	TObjectPtr<UImage> ItemIcon;

	/** Number of items, shown for items that stack */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Slot", meta=(BindWidget))
	TObjectPtr<UTextBlock> CountText;

	/** Optional. Shown while the mouse or a dragged stack is over the slot, and on the slot a drag started from until the drag ends. */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Slot", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> HighlightBorder;

	/** Optional. The slot's background, hidden in the drag visual so only the item follows the cursor. */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Slot", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> SlotBackground;

	/** Called after the slot shows a different stack. Implement it for extra visuals. */
	UFUNCTION(BlueprintImplementableEvent, Category="Inventory Slot")
	void OnStackShown(const FRafItemStack& Stack);

	/** Makes the slot take mouse input and shows its current stack */
	virtual void NativeOnInitialized() override;

	/** Hides the highlight and shows the current stack */
	virtual void NativeConstruct() override;

	/** Starts a drag, or quick-moves on Shift+click */
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** Creates the drag operation and its visual, and keeps the slot highlighted until the drag ends */
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;

	/** Asks the server to move the dragged items here */
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

	/** Highlights the slot */
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** Removes the highlight, unless a drag started from this slot */
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	/** Highlights the slot under a dragged stack */
	virtual void NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

	/** Removes the highlight when a dragged stack leaves, unless the drag started from this slot */
	virtual void NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

private:

	/** Removes the highlight a drag kept on this slot, once the drag is dropped or cancelled */
	UFUNCTION()
	void OnDragEnded(UDragDropOperation* Operation);

	/** Returns the owning player's pawn's inventory user, which sends requests to the server */
	URafInventoryUserComponent* GetInventoryUser() const;

	/** Records whether the mouse or a dragged stack is over the slot, and updates the highlight */
	void SetUnderCursor(bool bUnderCursor);

	/** Shows HighlightBorder while the slot is under the cursor or a drag from it is going on */
	void UpdateHighlight();

	/** Inventory this slot shows */
	TWeakObjectPtr<URafInventoryComponent> Inventory;

	/** Index of the slot in Inventory */
	int32 SlotIndex = INDEX_NONE;

	/** Stack currently shown */
	UPROPERTY(Transient)
	FRafItemStack ShownStack;

	/** Mouse button that started the pending drag: left carries the whole stack, right half */
	FKey DragButton;

	/** Whether the mouse or a dragged stack is over the slot */
	bool bIsUnderCursor = false;

	/** Whether a drag that started from this slot is still going on */
	bool bIsDragSource = false;
};
