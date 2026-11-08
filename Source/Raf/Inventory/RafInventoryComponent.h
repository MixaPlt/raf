#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafItemStack.h"
#include "RafSaveable.h"
#include "RafInventoryComponent.generated.h"

class URafItemDefinition;
class URafInventoryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafInventoryChangedSignature, URafInventoryComponent*, Inventory);

/**
 *  A fixed number of item slots, each holding one kind of item up to that item's max stack.
 *  Put it on anything that holds items: characters (ARafCharacter has Inventory and Hotbar), crates, vehicles.
 *
 *  The server owns the contents. The server-only functions here change them directly, for game code
 *  such as pickups or loot; players ask for changes through URafInventoryUserComponent, which checks
 *  them first. The slots replicate as a plain array, so the index is the slot and only changed slots
 *  are sent. Player inventories set bReplicateToOwnerOnly, so other players never receive them.
 *  OnInventoryChanged fires on every machine that has the contents, the host included.
 *
 *  Create it in a C++ constructor or the Blueprint Components panel so server RPCs can refer to it,
 *  and turn on Replicates on its actor, or clients never see the contents.
 *
 *  The slots are saved with the world: with their player for a pawn's inventories, and with the actor for others
 *  whose actor has a Raf Save component (see Source/Raf/Save).
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafInventoryComponent : public UActorComponent, public IRafSaveable
{
	GENERATED_BODY()

public:

	/** Called when any slot changes: on the server when it changes them, on clients when the change arrives */
	UPROPERTY(BlueprintAssignable, Category="Inventory")
	FRafInventoryChangedSignature OnInventoryChanged;

	/** Name players see for this inventory, for example "Crate" */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory")
	FText DisplayName;

	/** Number of slots. The server creates them when play starts, so changes after that have no effect. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory", meta=(ClampMin="1", ClampMax="200", UIMin="1", UIMax="200"))
	int32 SlotCount = 24;

	/** Items the server adds when play starts. They stack and fill slots the way AddItem does. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory")
	TArray<FRafItemStack> StartingItems;

	/**
	 *  Order in which a pawn's own inventories take picked-up items, highest first. Matching stacks are
	 *  topped up in this order before any new stack starts, and new stacks go in this order too.
	 *  Only matters for inventories on a pawn with a URafInventoryUserComponent.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory")
	int32 PickupPriority = 0;

	/**
	 *  Replicates the slots only to the machine of the player who owns this actor. Turn it on for player
	 *  inventories and leave it off for containers that other players open. It's read once, when the
	 *  component starts replicating, so set it in defaults.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Inventory|Replication")
	bool bReplicateToOwnerOnly = false;

	/** Constructor */
	URafInventoryComponent();

	/** Returns the number of slots. 0 on clients until the slots first replicate. */
	UFUNCTION(BlueprintPure, Category="Inventory")
	int32 GetSlotCount() const { return Slots.Num(); }

	/** Returns true if SlotIndex is a slot of this inventory */
	UFUNCTION(BlueprintPure, Category="Inventory")
	bool IsValidSlot(int32 SlotIndex) const { return Slots.IsValidIndex(SlotIndex); }

	/** Returns what a slot holds, or an empty stack for an invalid slot */
	UFUNCTION(BlueprintPure, Category="Inventory")
	FRafItemStack GetSlot(int32 SlotIndex) const;

	/** Returns all slots. Don't keep pointers into it: replication can reallocate the array. */
	const TArray<FRafItemStack>& GetSlots() const { return Slots; }

	/** Returns how many of Item this inventory holds in total */
	UFUNCTION(BlueprintPure, Category="Inventory")
	int32 GetItemCount(const URafItemDefinition* Item) const;

	/** Returns how many more of Item fit, counting matching stacks and empty slots */
	UFUNCTION(BlueprintPure, Category="Inventory")
	int32 GetRoomFor(const URafItemDefinition* Item) const;

	/** Returns DisplayName, or the component name when it's empty */
	UFUNCTION(BlueprintPure, Category="Inventory")
	FText GetDisplayName() const;

	/** Server only: adds up to Count of Item, topping up matching stacks before using empty slots. Returns how many were added. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	int32 AddItem(URafItemDefinition* Item, int32 Count);

	/** Server only: adds up to Count of Item to stacks of it that aren't full, without starting new ones. Returns how many were added. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	int32 AddToExistingStacks(URafItemDefinition* Item, int32 Count);

	/** Server only: adds up to Count of Item as new stacks in empty slots. Returns how many were added. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	int32 AddToEmptySlots(URafItemDefinition* Item, int32 Count);

	/** Server only: removes up to Count of Item, starting from the last slot. Returns how many were removed. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	int32 RemoveItem(const URafItemDefinition* Item, int32 Count);

	/** Server only: removes up to Count from one slot and returns what was removed */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	FRafItemStack RemoveFromSlot(int32 SlotIndex, int32 Count);

	/**
	 *  Server only: moves Count items from FromSlot of this inventory to ToSlot of To, which may be this inventory.
	 *  Into an empty slot it moves Count (a split when that's less than the stack). Onto the same item it merges
	 *  up to the max stack and leaves the rest. Onto a different item it swaps, but only when moving the whole
	 *  stack. Returns false when nothing changed.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	bool MoveItem(int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count);

	/** Replicates the slots */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Applies bReplicateToOwnerOnly to the slots' replication condition */
	virtual void GetReplicatedCustomConditionState(FCustomPropertyConditionState& OutActiveState) const override;

	/** After the world save restored the slots: fits them to SlotCount and the items' max stacks, then broadcasts OnInventoryChanged */
	virtual void OnRafLoaded_Implementation() override;

protected:

	/** On the server, creates the slots and adds StartingItems */
	virtual void BeginPlay() override;

	/** Passes replicated changes on to OnInventoryChanged */
	UFUNCTION()
	void OnRep_Slots();

private:

	/** Returns true on the server; logs and returns false elsewhere */
	bool CanModify(const TCHAR* FunctionName) const;

	/** Adds to matching stacks and/or empty slots without broadcasting. Returns how many were added. */
	int32 AddInternal(URafItemDefinition* Item, int32 Count, bool bToExistingStacks, bool bToEmptySlots);

	/** Broadcasts OnInventoryChanged on the server, since C++ RepNotifies don't run there */
	void NotifyChanged();

	/** On a server, warns once if the actor doesn't replicate, because then clients never see the contents */
	void WarnIfContentsCannotReplicate();

	/** The slots; the index is the slot number. Empty slots are {null, 0}. Replicated, and saved with the world. */
	UPROPERTY(VisibleInstanceOnly, ReplicatedUsing=OnRep_Slots, SaveGame, Category="Inventory")
	TArray<FRafItemStack> Slots;

	/** True once WarnIfContentsCannotReplicate has warned */
	bool bWarnedContentsCannotReplicate = false;
};
