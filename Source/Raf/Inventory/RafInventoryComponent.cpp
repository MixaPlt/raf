#include "RafInventoryComponent.h"
#include "RafItemDefinition.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

URafInventoryComponent::URafInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// the contents replicate, and server RPCs can only refer to replicated components
	SetIsReplicatedByDefault(true);

	DisplayName = NSLOCTEXT("RafInventory", "DefaultInventoryName", "Inventory");
}

void URafInventoryComponent::BeginPlay()
{
	Super::BeginPlay();

	// clients get the slots through replication
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	Slots.SetNum(SlotCount);

	for (const FRafItemStack& Stack : StartingItems)
	{
		if (Stack.IsEmpty())
		{
			continue;
		}

		const int32 Added = AddInternal(Stack.Item, Stack.Count, true, true);
		if (Added < Stack.Count)
		{
			UE_LOG(LogRaf, Warning, TEXT("Inventory '%s' on '%s' has no room for %d of its starting %s"),
				*GetName(), *GetNameSafe(Owner), Stack.Count - Added, *Stack.ToString());
		}
	}

	NotifyChanged();
}

FRafItemStack URafInventoryComponent::GetSlot(int32 SlotIndex) const
{
	return Slots.IsValidIndex(SlotIndex) ? Slots[SlotIndex] : FRafItemStack();
}

int32 URafInventoryComponent::GetItemCount(const URafItemDefinition* Item) const
{
	if (!Item)
	{
		return 0;
	}

	int32 Total = 0;
	for (const FRafItemStack& Slot : Slots)
	{
		if (Slot.Item == Item)
		{
			Total += Slot.Count;
		}
	}

	return Total;
}

int32 URafInventoryComponent::GetRoomFor(const URafItemDefinition* Item) const
{
	if (!Item)
	{
		return 0;
	}

	const int64 MaxStack = Item->GetMaxStackSize();
	int64 Room = 0;
	for (const FRafItemStack& Slot : Slots)
	{
		if (Slot.IsEmpty())
		{
			Room += MaxStack;
		}
		else if (Slot.Item == Item)
		{
			Room += FMath::Max<int64>(0, MaxStack - Slot.Count);
		}
	}

	return static_cast<int32>(FMath::Min<int64>(Room, MAX_int32));
}

FText URafInventoryComponent::GetDisplayName() const
{
	return DisplayName.IsEmpty() ? FText::FromName(GetFName()) : DisplayName;
}

int32 URafInventoryComponent::AddItem(URafItemDefinition* Item, int32 Count)
{
	if (!CanModify(TEXT("AddItem")))
	{
		return 0;
	}

	const int32 Added = AddInternal(Item, Count, true, true);
	if (Added > 0)
	{
		NotifyChanged();
	}

	return Added;
}

int32 URafInventoryComponent::AddToExistingStacks(URafItemDefinition* Item, int32 Count)
{
	if (!CanModify(TEXT("AddToExistingStacks")))
	{
		return 0;
	}

	const int32 Added = AddInternal(Item, Count, true, false);
	if (Added > 0)
	{
		NotifyChanged();
	}

	return Added;
}

int32 URafInventoryComponent::AddToEmptySlots(URafItemDefinition* Item, int32 Count)
{
	if (!CanModify(TEXT("AddToEmptySlots")))
	{
		return 0;
	}

	const int32 Added = AddInternal(Item, Count, false, true);
	if (Added > 0)
	{
		NotifyChanged();
	}

	return Added;
}

int32 URafInventoryComponent::RemoveItem(const URafItemDefinition* Item, int32 Count)
{
	if (!CanModify(TEXT("RemoveItem")) || !Item || Count <= 0)
	{
		return 0;
	}

	// from the back, so the first slots, where players keep what they use, empty last
	int32 Remaining = Count;
	for (int32 SlotIndex = Slots.Num() - 1; SlotIndex >= 0 && Remaining > 0; --SlotIndex)
	{
		FRafItemStack& Slot = Slots[SlotIndex];
		if (Slot.Item != Item || Slot.Count <= 0)
		{
			continue;
		}

		const int32 Removed = FMath::Min(Remaining, Slot.Count);
		Slot.Count -= Removed;
		Remaining -= Removed;

		if (Slot.Count <= 0)
		{
			Slot = FRafItemStack();
		}
	}

	if (Remaining < Count)
	{
		NotifyChanged();
	}

	return Count - Remaining;
}

FRafItemStack URafInventoryComponent::RemoveFromSlot(int32 SlotIndex, int32 Count)
{
	if (!CanModify(TEXT("RemoveFromSlot")) || !Slots.IsValidIndex(SlotIndex) || Count <= 0)
	{
		return FRafItemStack();
	}

	FRafItemStack& Slot = Slots[SlotIndex];
	if (Slot.IsEmpty())
	{
		return FRafItemStack();
	}

	const FRafItemStack Removed(Slot.Item, FMath::Min(Count, Slot.Count));
	Slot.Count -= Removed.Count;

	if (Slot.Count <= 0)
	{
		Slot = FRafItemStack();
	}

	NotifyChanged();
	return Removed;
}

bool URafInventoryComponent::MoveItem(int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count)
{
	if (!CanModify(TEXT("MoveItem")) || !To || !To->CanModify(TEXT("MoveItem")))
	{
		return false;
	}

	if (!Slots.IsValidIndex(FromSlot) || !To->Slots.IsValidIndex(ToSlot) || Count <= 0 || (To == this && FromSlot == ToSlot))
	{
		return false;
	}

	FRafItemStack& Source = Slots[FromSlot];
	FRafItemStack& Target = To->Slots[ToSlot];
	if (Source.IsEmpty())
	{
		return false;
	}

	const int32 Amount = FMath::Min(Count, Source.Count);

	if (Target.IsEmpty())
	{
		// cap at the max stack in case the source holds more than a slot should
		const int32 Moved = FMath::Min(Amount, Source.GetMaxStackSize());
		Target = FRafItemStack(Source.Item, Moved);
		Source.Count -= Moved;
	}
	else if (Target.Item == Source.Item)
	{
		const int32 Moved = FMath::Min(Amount, FMath::Max(0, Target.GetMaxStackSize() - Target.Count));
		if (Moved <= 0)
		{
			return false;
		}

		Target.Count += Moved;
		Source.Count -= Moved;
	}
	else
	{
		// different items only trade places as whole stacks, so nothing ends up half in two places
		if (Amount != Source.Count)
		{
			return false;
		}

		Swap(Source, Target);
	}

	if (Source.Count <= 0)
	{
		Source = FRafItemStack();
	}

	NotifyChanged();
	if (To != this)
	{
		To->NotifyChanged();
	}

	return true;
}

void URafInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// the condition is picked per inventory in GetReplicatedCustomConditionState
	FDoRepLifetimeParams Params;
	Params.Condition = COND_Dynamic;
	DOREPLIFETIME_WITH_PARAMS_FAST(URafInventoryComponent, Slots, Params);
}

void URafInventoryComponent::GetReplicatedCustomConditionState(FCustomPropertyConditionState& OutActiveState) const
{
	Super::GetReplicatedCustomConditionState(OutActiveState);

	DOREPDYNAMICCONDITION_INITCONDITION_FAST(URafInventoryComponent, Slots, bReplicateToOwnerOnly ? COND_OwnerOnly : COND_None);
}

void URafInventoryComponent::OnRep_Slots()
{
	OnInventoryChanged.Broadcast(this);
}

void URafInventoryComponent::OnRafLoaded_Implementation()
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	// the inventory may have changed since it was saved: its slot count, an item's max stack, or an item asset that's
	// gone. Stacks keep their slots where they still fit, and the rest is added like a pickup
	const TArray<FRafItemStack> SavedSlots = MoveTemp(Slots);
	Slots.Reset();
	Slots.SetNum(SlotCount);

	TArray<FRafItemStack> Overflow;
	for (int32 SlotIndex = 0; SlotIndex < SavedSlots.Num(); ++SlotIndex)
	{
		const FRafItemStack& Stack = SavedSlots[SlotIndex];
		if (!Stack.Item)
		{
			if (Stack.Count > 0)
			{
				UE_LOG(LogRaf, Warning, TEXT("Inventory '%s' on '%s': the item saved in slot %d no longer exists, so those %d are gone"),
					*GetName(), *GetNameSafe(Owner), SlotIndex, Stack.Count);
			}

			continue;
		}

		if (Stack.Count <= 0)
		{
			continue;
		}

		const int32 Kept = Slots.IsValidIndex(SlotIndex) ? FMath::Min(Stack.Count, Stack.GetMaxStackSize()) : 0;
		if (Kept > 0)
		{
			Slots[SlotIndex] = FRafItemStack(Stack.Item, Kept);
		}

		if (Stack.Count > Kept)
		{
			Overflow.Emplace(Stack.Item, Stack.Count - Kept);
		}
	}

	for (const FRafItemStack& Stack : Overflow)
	{
		const int32 Added = AddInternal(Stack.Item, Stack.Count, true, true);
		if (Added < Stack.Count)
		{
			UE_LOG(LogRaf, Warning, TEXT("Inventory '%s' on '%s' has no room for %d of its saved %s, so they're gone"),
				*GetName(), *GetNameSafe(Owner), Stack.Count - Added, *Stack.ToString());
		}
	}

	NotifyChanged();
}

bool URafInventoryComponent::CanModify(const TCHAR* FunctionName) const
{
	const AActor* const Owner = GetOwner();
	if (Owner && Owner->HasAuthority())
	{
		return true;
	}

	UE_LOG(LogRaf, Warning, TEXT("%s on inventory '%s' of '%s' ignored: only the server changes inventories. Players ask through URafInventoryUserComponent."),
		FunctionName, *GetName(), *GetNameSafe(Owner));
	return false;
}

int32 URafInventoryComponent::AddInternal(URafItemDefinition* Item, int32 Count, bool bToExistingStacks, bool bToEmptySlots)
{
	if (!Item || Count <= 0)
	{
		return 0;
	}

	const int32 MaxStack = Item->GetMaxStackSize();
	int32 Remaining = Count;

	if (bToExistingStacks)
	{
		for (FRafItemStack& Slot : Slots)
		{
			if (Remaining <= 0)
			{
				break;
			}

			if (Slot.Item == Item && Slot.Count > 0 && Slot.Count < MaxStack)
			{
				const int32 Added = FMath::Min(Remaining, MaxStack - Slot.Count);
				Slot.Count += Added;
				Remaining -= Added;
			}
		}
	}

	if (bToEmptySlots)
	{
		for (FRafItemStack& Slot : Slots)
		{
			if (Remaining <= 0)
			{
				break;
			}

			if (Slot.IsEmpty())
			{
				const int32 Added = FMath::Min(Remaining, MaxStack);
				Slot = FRafItemStack(Item, Added);
				Remaining -= Added;
			}
		}
	}

	return Count - Remaining;
}

void URafInventoryComponent::NotifyChanged()
{
	// sends the change now, and wakes a dormant owner, such as a megastructure part, that wouldn't send it otherwise
	if (AActor* const Owner = GetOwner())
	{
		Owner->ForceNetUpdate();
	}

	OnInventoryChanged.Broadcast(this);

	WarnIfContentsCannotReplicate();
}

void URafInventoryComponent::WarnIfContentsCannotReplicate()
{
#if !UE_BUILD_SHIPPING
	const AActor* const Owner = GetOwner();
	if (bWarnedContentsCannotReplicate || !Owner || Owner->GetIsReplicated())
	{
		return;
	}

	// only servers have clients that would miss the change
	const ENetMode NetMode = Owner->GetNetMode();
	if (NetMode != NM_ListenServer && NetMode != NM_DedicatedServer)
	{
		return;
	}

	bWarnedContentsCannotReplicate = true;
	UE_LOG(LogRaf, Warning, TEXT("Inventory '%s' on '%s': the actor doesn't replicate, so clients won't see its contents or be able to use it. Turn on Replicates in the actor's Class Defaults."),
		*GetName(), *GetNameSafe(Owner));
#endif
}
