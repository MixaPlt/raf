#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafHUDWidget.generated.h"

class URafInventoryComponent;
class URafInventoryScreenComponent;
class UWidget;

/**
 *  Base class for the player's HUD (WBP_HUD). Follows the owning player's inventory screen
 *  (URafInventoryScreenComponent): PlayerInventoryPanel shows while the screen is open, and
 *  ContainerInventoryPanel only while it shows a container. Hidden panels keep their space, so the
 *  layout doesn't shift. The hotbar, the interaction prompt and the rest of the layout stay as the
 *  Blueprint sets them.
 *
 *  The panels are found by name, so keep the names PlayerInventoryPanel and ContainerInventoryPanel.
 *
 *  A dragged stack let go over a panel but not on a slot ends up here and is kept, so only stacks let go
 *  outside the panels drop into the world (URafItemDragDropOperation).
 */
UCLASS(abstract)
class URafHUDWidget : public UUserWidget
{
	GENERATED_BODY()

protected:

	/** Panel for the player's own inventory, shown while the inventory screen is open */
	UPROPERTY(BlueprintReadOnly, Category="HUD", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> PlayerInventoryPanel;

	/** Panel for the open container's inventory, shown while the inventory screen shows a container */
	UPROPERTY(BlueprintReadOnly, Category="HUD", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> ContainerInventoryPanel;

	/** Starts following the owning player's inventory screen */
	virtual void NativeConstruct() override;

	/** Stops following it */
	virtual void NativeDestruct() override;

	/** Keeps a dragged stack let go over an inventory panel but not on a slot, so it doesn't drop into the world */
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

	/** Called after the panels are shown or hidden. Implement it for animations, or to point inventory widgets at Container. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD")
	void OnInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container);

private:

	/** Shows or hides the inventory panels */
	UFUNCTION()
	void HandleInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container);

	/** Inventory screen the HUD follows */
	TWeakObjectPtr<URafInventoryScreenComponent> InventoryScreen;
};
