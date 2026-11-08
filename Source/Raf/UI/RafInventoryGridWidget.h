#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafInventoryGridWidget.generated.h"

class APawn;
class APlayerController;
class UPanelWidget;
class UTextBlock;
class URafInventoryComponent;
class URafInventoryScreenComponent;
class URafInventorySlotWidget;

/** Which inventory an inventory grid shows */
UENUM(BlueprintType)
enum class ERafInventoryGridSource : uint8
{
	/** The possessed pawn's main inventory (ARafCharacter::GetInventory) */
	Inventory,

	/** The possessed pawn's hotbar (ARafCharacter::GetHotbar) */
	Hotbar,

	/** The container the player's inventory screen shows */
	Container,

	/** Whatever SetInventory is given */
	Manual
};

/**
 *  A grid of inventory slots: one URafInventorySlotWidget per slot, kept up to date through the inventory's
 *  OnInventoryChanged. It binds itself to Source and rebinds when the possessed pawn or the open container
 *  changes, so it works anywhere in the HUD.
 *
 *  Make a Widget Blueprint from it with a UniformGridPanel named SlotPanel and, optionally, a TextBlock named
 *  TitleText for the inventory's name, and set Slot Widget Class. Any other panel works as SlotPanel too;
 *  slots are then added in order and Columns is ignored.
 */
UCLASS(abstract)
class URafInventoryGridWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Which inventory this grid shows */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory Grid")
	ERafInventoryGridSource Source = ERafInventoryGridSource::Inventory;

	/** Widget created for each slot */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory Grid")
	TSubclassOf<URafInventorySlotWidget> SlotWidgetClass;

	/** Slots per row when SlotPanel is a UniformGridPanel */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory Grid", meta=(ClampMin="1", UIMin="1"))
	int32 Columns = 6;

	/** Shows the inventory's name in TitleText */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory Grid")
	bool bShowTitle = true;

#if WITH_EDITORONLY_DATA
	/** Number of empty slots shown in the widget designer, to lay the grid out */
	UPROPERTY(EditAnywhere, Category="Inventory Grid", meta=(ClampMin="0", UIMin="0"))
	int32 PreviewSlotCount = 24;
#endif

	/** Shows Inventory, or nothing when it's null. Grids whose Source isn't Manual replace it when their source changes. */
	UFUNCTION(BlueprintCallable, Category="Inventory Grid")
	void SetInventory(URafInventoryComponent* Inventory);

	/** Returns the inventory the grid shows, or null */
	UFUNCTION(BlueprintPure, Category="Inventory Grid")
	URafInventoryComponent* GetInventory() const;

protected:

	/** Panel the slots go in. A UniformGridPanel lays them out in rows of Columns. */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Grid", meta=(BindWidget))
	TObjectPtr<UPanelWidget> SlotPanel;

	/** Optional. Shows the inventory's name. */
	UPROPERTY(BlueprintReadOnly, Category="Inventory Grid", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** Fills the designer preview with empty slots */
	virtual void NativePreConstruct() override;

	/** Starts following Source */
	virtual void NativeConstruct() override;

	/** Stops following it */
	virtual void NativeDestruct() override;

private:

	/** Shows the new pawn's inventory or hotbar */
	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	/** Shows the container the inventory screen now shows */
	UFUNCTION()
	void OnInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container);

	/** Updates the slots when the inventory changes */
	UFUNCTION()
	void OnInventoryChanged(URafInventoryComponent* ChangedInventory);

	/** Shows Pawn's inventory or hotbar, depending on Source */
	void ShowPawnInventory(APawn* Pawn);

	/** Makes one slot widget per slot of the bound inventory and points each at its slot */
	void RebuildSlots();

	/** Adds or removes slot widgets until there are Count */
	void SetSlotWidgetCount(int32 Count);

	/** Shows the bound inventory's name, or hides TitleText */
	void UpdateTitle();

	/** Inventory the grid shows */
	TWeakObjectPtr<URafInventoryComponent> BoundInventory;

	/** Player whose pawn changes the grid follows (Inventory and Hotbar sources) */
	TWeakObjectPtr<APlayerController> BoundPlayer;

	/** Inventory screen whose container the grid follows (Container source) */
	TWeakObjectPtr<URafInventoryScreenComponent> BoundScreen;

	/** Slot widgets, in slot order */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URafInventorySlotWidget>> SlotWidgets;
};
