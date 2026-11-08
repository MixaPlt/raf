#include "RafInventoryUserComponent.h"
#include "RafInventoryComponent.h"
#include "RafItemDefinition.h"
#include "RafItemDrop.h"
#include "RafInteractionLibrary.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Raf.h"

URafInventoryUserComponent::URafInventoryUserComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// server RPCs and the replicated open container need a replicated component
	SetIsReplicatedByDefault(true);

	DropClass = ARafItemDrop::StaticClass();
}

void URafInventoryUserComponent::GetOwnInventories(TArray<URafInventoryComponent*>& OutInventories) const
{
	OutInventories.Reset();

	if (const AActor* const Owner = GetOwner())
	{
		Owner->GetComponents<URafInventoryComponent>(OutInventories);
	}

	// stable, so inventories with equal priority keep their component order
	OutInventories.StableSort([](const URafInventoryComponent& A, const URafInventoryComponent& B)
	{
		return A.PickupPriority > B.PickupPriority;
	});
}

bool URafInventoryUserComponent::IsOwnInventory(const URafInventoryComponent* Inventory) const
{
	return Inventory && Inventory->GetOwner() == GetOwner();
}

int32 URafInventoryUserComponent::GetRoomFor(const URafItemDefinition* Item) const
{
	TArray<URafInventoryComponent*> OwnInventories;
	GetOwnInventories(OwnInventories);

	int64 Room = 0;
	for (const URafInventoryComponent* const Inventory : OwnInventories)
	{
		Room += Inventory->GetRoomFor(Item);
	}

	return static_cast<int32>(FMath::Min<int64>(Room, MAX_int32));
}

void URafInventoryUserComponent::RequestMoveItem(URafInventoryComponent* From, int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count)
{
	if (!CanSendRequests(TEXT("RequestMoveItem")) || !From || !To)
	{
		return;
	}

	// the slot already looks empty to this player, so there's nothing to ask for
	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Source.IsEmpty())
	{
		return;
	}

	ServerMoveItem(From, FromSlot, To, ToSlot, Count, Source.Item);
}

void URafInventoryUserComponent::RequestQuickMoveItem(URafInventoryComponent* From, int32 FromSlot)
{
	if (!CanSendRequests(TEXT("RequestQuickMoveItem")) || !From)
	{
		return;
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Source.IsEmpty())
	{
		return;
	}

	ServerQuickMoveItem(From, FromSlot, Source.Item);
}

void URafInventoryUserComponent::RequestDropItem(URafInventoryComponent* From, int32 FromSlot, int32 Count)
{
	if (!CanSendRequests(TEXT("RequestDropItem")) || !From)
	{
		return;
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Source.IsEmpty())
	{
		return;
	}

	ServerDropItem(From, FromSlot, Count, Source.Item);
}

void URafInventoryUserComponent::RequestCloseContainer()
{
	if (!CanSendRequests(TEXT("RequestCloseContainer")) || !OpenedContainer)
	{
		return;
	}

	ServerCloseContainer();
}

void URafInventoryUserComponent::ServerMoveItem_Implementation(URafInventoryComponent* From, int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count, URafItemDefinition* ExpectedItem)
{
	if (!CanUseInventory(From, TEXT("move items out of")) || !CanUseInventory(To, TEXT("move items into")))
	{
		return;
	}

	if (!CheckSourceSlot(From, FromSlot, ExpectedItem, TEXT("move")))
	{
		return;
	}

	if (!To->IsValidSlot(ToSlot))
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't move items to slot %d of '%s': it has %d slots"),
			*GetNameSafe(GetOwner()), ToSlot, *To->GetName(), To->GetSlotCount());
		return;
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Count < 1 || Count > Source.Count)
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't move %d from slot %d of '%s': it holds %s"),
			*GetNameSafe(GetOwner()), Count, FromSlot, *From->GetName(), *Source.ToString());
		return;
	}

	if (!From->MoveItem(FromSlot, To, ToSlot, Count))
	{
		UE_LOG(LogRaf, Log, TEXT("%s's move from slot %d of '%s' to slot %d of '%s' changed nothing: the target stack is full, or a partial stack can't swap with another item"),
			*GetNameSafe(GetOwner()), FromSlot, *From->GetName(), ToSlot, *To->GetName());
	}
}

void URafInventoryUserComponent::ServerQuickMoveItem_Implementation(URafInventoryComponent* From, int32 FromSlot, URafItemDefinition* ExpectedItem)
{
	if (!CanUseInventory(From, TEXT("quick move items out of")) || !CheckSourceSlot(From, FromSlot, ExpectedItem, TEXT("quick move")))
	{
		return;
	}

	// the pawn's own inventories trade with the open container; with none open, they trade with each other
	TArray<URafInventoryComponent*> Targets;
	if (!IsOwnInventory(From))
	{
		GetOwnInventories(Targets);
	}
	else if (OpenedContainer)
	{
		if (!CanUseInventory(OpenedContainer, TEXT("quick move items into")))
		{
			return;
		}

		Targets.Add(OpenedContainer);
	}
	else
	{
		GetOwnInventories(Targets);
		Targets.Remove(From);
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	const int32 Moved = AddToInventories(Targets, Source.Item, Source.Count);
	if (Moved > 0)
	{
		From->RemoveFromSlot(FromSlot, Moved);
	}
	else
	{
		UE_LOG(LogRaf, Log, TEXT("%s's quick move of %s from slot %d of '%s' found no room"),
			*GetNameSafe(GetOwner()), *Source.ToString(), FromSlot, *From->GetName());
	}
}

void URafInventoryUserComponent::ServerCloseContainer_Implementation()
{
	CloseContainer();
}

void URafInventoryUserComponent::ServerDropItem_Implementation(URafInventoryComponent* From, int32 FromSlot, int32 Count, URafItemDefinition* ExpectedItem)
{
	if (!CanUseInventory(From, TEXT("drop items out of")) || !CheckSourceSlot(From, FromSlot, ExpectedItem, TEXT("drop")))
	{
		return;
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Count < 1 || Count > Source.Count)
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't drop %d from slot %d of '%s': it holds %s"),
			*GetNameSafe(GetOwner()), Count, FromSlot, *From->GetName(), *Source.ToString());
		return;
	}

	DropItem(From, FromSlot, Count);
}

ARafItemDrop* URafInventoryUserComponent::DropItem(URafInventoryComponent* From, int32 FromSlot, int32 Count)
{
	AActor* const Owner = GetOwner();
	UWorld* const World = GetWorld();
	if (!Owner || !Owner->HasAuthority() || !World || !From || Count <= 0)
	{
		return nullptr;
	}

	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Source.IsEmpty())
	{
		return nullptr;
	}

	// toss it the way the pawn looks, from just in front of its eyes. The sweep uses the item's own size, so a
	// wall closer than DropForwardDistance stops the item short of it instead of letting it start inside
	APawn* const Pawn = GetOwnerPawn();
	const FVector EyeLocation = Pawn ? Pawn->GetPawnViewLocation() : Owner->GetActorLocation();
	const FRotator AimRotation = Pawn ? Pawn->GetBaseAimRotation() : Owner->GetActorRotation();
	const FVector AimDirection = AimRotation.Vector();

	FVector DropLocation = EyeLocation + AimDirection * DropForwardDistance;
	FHitResult Hit;
	const FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RafItemDropPlacement), false, Owner);
	const FCollisionShape ItemShape = FCollisionShape::MakeSphere(ARafItemDrop::GetDropRadius(Source.Item));
	if (World->SweepSingleByChannel(Hit, EyeLocation, DropLocation, FQuat::Identity, ECC_Visibility, ItemShape, QueryParams))
	{
		DropLocation = Hit.Location;
	}

	const FVector Velocity = AimDirection * DropTossSpeed + (Pawn ? Pawn->GetVelocity() : FVector::ZeroVector);
	const FTransform DropTransform(FRotator(0.0f, AimRotation.Yaw, 0.0f), DropLocation);

	const FRafItemStack Removed = From->RemoveFromSlot(FromSlot, Count);
	ARafItemDrop* const Drop = ARafItemDrop::SpawnDrop(World, DropClass, Removed, DropTransform, Velocity, Pawn);
	if (!Drop)
	{
		// don't lose the items
		From->AddItem(Removed.Item, Removed.Count);
		UE_LOG(LogRaf, Error, TEXT("%s couldn't drop %s: the drop didn't spawn, so the items went back"), *GetNameSafe(Owner), *Removed.ToString());
		return nullptr;
	}

	UE_LOG(LogRaf, Log, TEXT("%s dropped %s from slot %d of '%s' as %s"), *GetNameSafe(Owner), *Removed.ToString(), FromSlot, *From->GetName(), *Drop->GetName());
	return Drop;
}

bool URafInventoryUserComponent::OpenContainer(URafInventoryComponent* Container, UObject* AccessPoint)
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return false;
	}

	if (!Container || IsOwnInventory(Container))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s can't open '%s' as a container"), *GetNameSafe(Owner), *GetNameSafe(Container));
		return false;
	}

	OpenedContainerAccessPoint = AccessPoint;
	if (OpenedContainer == Container)
	{
		return true;
	}

	OpenedContainer = Container;

	// the owning client can only resolve a container whose actor replicates
	const AActor* const ContainerActor = Container->GetOwner();
	if (ContainerActor && !ContainerActor->GetIsReplicated() && Owner->GetNetMode() != NM_Standalone)
	{
		UE_LOG(LogRaf, Warning, TEXT("Container '%s' on '%s' was opened, but its actor doesn't replicate, so clients can't see or use it. Turn on Replicates in the actor's Class Defaults."),
			*Container->GetName(), *GetNameSafe(ContainerActor));
	}

	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(ContainerRangeTimer, this, &URafInventoryUserComponent::CheckContainerRange, ContainerRangeCheckInterval, true);
	}

	UE_LOG(LogRaf, Log, TEXT("%s opened '%s' on %s"), *GetNameSafe(Owner), *Container->GetName(), *GetNameSafe(ContainerActor));

	// the host's own player hears about it here; clients get OnRep_OpenedContainer
	OnOpenContainerChanged.Broadcast(OpenedContainer);
	return true;
}

void URafInventoryUserComponent::CloseContainer()
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	// the container can already be gone, and its pointer cleared, while the timer still runs
	const bool bWasOpen = OpenedContainer != nullptr || ContainerRangeTimer.IsValid();

	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ContainerRangeTimer);
	}

	OpenedContainer = nullptr;
	OpenedContainerAccessPoint = nullptr;

	if (bWasOpen)
	{
		UE_LOG(LogRaf, Log, TEXT("%s closed their container"), *GetNameSafe(Owner));
		OnOpenContainerChanged.Broadcast(nullptr);
	}
}

int32 URafInventoryUserComponent::AddToOwnInventories(URafItemDefinition* Item, int32 Count)
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return 0;
	}

	TArray<URafInventoryComponent*> OwnInventories;
	GetOwnInventories(OwnInventories);
	return AddToInventories(OwnInventories, Item, Count);
}

void URafInventoryUserComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(URafInventoryUserComponent, OpenedContainer, COND_OwnerOnly);
}

void URafInventoryUserComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseContainer();

	Super::EndPlay(EndPlayReason);
}

void URafInventoryUserComponent::OnRep_OpenedContainer()
{
	OnOpenContainerChanged.Broadcast(OpenedContainer);
}

APawn* URafInventoryUserComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

bool URafInventoryUserComponent::CanSendRequests(const TCHAR* FunctionName) const
{
	const APawn* const Pawn = GetOwnerPawn();
	const AController* const Controller = Pawn ? Pawn->GetController() : nullptr;
	if (Controller && Controller->IsLocalPlayerController())
	{
		return true;
	}

	UE_LOG(LogRaf, Warning, TEXT("%s on '%s' ignored: requests come from the machine of the player controlling the pawn. Server code can change inventories directly."),
		FunctionName, *GetNameSafe(GetOwner()));
	return false;
}

bool URafInventoryUserComponent::CanUseInventory(const URafInventoryComponent* Inventory, const TCHAR* Action) const
{
	const AActor* const Owner = GetOwner();

	// a null inventory here usually means a client sent one the server can't look up
	if (!Inventory)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s tried to %s an inventory the server can't look up. Create inventory components in C++ constructors or the Blueprint Components panel, and make their actors replicate."),
			*GetNameSafe(Owner), Action);
		return false;
	}

	if (IsOwnInventory(Inventory))
	{
		return true;
	}

	if (Inventory != OpenedContainer)
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't %s '%s' on %s: it's neither theirs nor their open container"),
			*GetNameSafe(Owner), Action, *Inventory->GetName(), *GetNameSafe(Inventory->GetOwner()));
		return false;
	}

	const double Distance = GetDistanceToOpenContainer();
	if (Distance > MaxContainerDistance)
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't %s '%s' on %s: it's %.0f cm away"),
			*GetNameSafe(Owner), Action, *Inventory->GetName(), *GetNameSafe(Inventory->GetOwner()), Distance);
		return false;
	}

	return true;
}

bool URafInventoryUserComponent::CheckSourceSlot(const URafInventoryComponent* From, int32 FromSlot, const URafItemDefinition* ExpectedItem, const TCHAR* Action) const
{
	if (!From->IsValidSlot(FromSlot))
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't %s from slot %d of '%s': it has %d slots"),
			*GetNameSafe(GetOwner()), Action, FromSlot, *From->GetName(), From->GetSlotCount());
		return false;
	}

	// someone else may have changed the slot after this player saw it, for example another player in the same container
	const FRafItemStack Source = From->GetSlot(FromSlot);
	if (Source.IsEmpty() || Source.Item != ExpectedItem)
	{
		UE_LOG(LogRaf, Log, TEXT("%s's %s from slot %d of '%s' is out of date: they saw %s there, but it holds %s"),
			*GetNameSafe(GetOwner()), Action, FromSlot, *From->GetName(), *GetNameSafe(ExpectedItem), *Source.ToString());
		return false;
	}

	return true;
}

double URafInventoryUserComponent::GetDistanceToOpenContainer() const
{
	if (!IsValid(OpenedContainer))
	{
		return TNumericLimits<double>::Max();
	}

	const APawn* const Pawn = GetOwnerPawn();
	const FVector EyeLocation = Pawn ? Pawn->GetPawnViewLocation() : GetOwner()->GetActorLocation();

	if (IsValid(OpenedContainerAccessPoint))
	{
		return URafInteractionLibrary::GetDistanceToInteractable(OpenedContainerAccessPoint, EyeLocation);
	}

	const AActor* const ContainerActor = OpenedContainer->GetOwner();
	return ContainerActor ? FVector::Dist(ContainerActor->GetActorLocation(), EyeLocation) : TNumericLimits<double>::Max();
}

void URafInventoryUserComponent::CheckContainerRange()
{
	if (!IsValid(OpenedContainer) || !IsValid(OpenedContainer->GetOwner()))
	{
		UE_LOG(LogRaf, Log, TEXT("%s's open container is gone"), *GetNameSafe(GetOwner()));
		CloseContainer();
		return;
	}

	const double Distance = GetDistanceToOpenContainer();
	if (Distance > MaxContainerDistance)
	{
		UE_LOG(LogRaf, Log, TEXT("%s is %.0f cm from '%s', closing it"), *GetNameSafe(GetOwner()), Distance, *OpenedContainer->GetName());
		CloseContainer();
	}
}

int32 URafInventoryUserComponent::AddToInventories(TConstArrayView<URafInventoryComponent*> Inventories, URafItemDefinition* Item, int32 Count)
{
	int32 Remaining = Count;

	// top up matching stacks everywhere before starting new ones
	for (URafInventoryComponent* const Inventory : Inventories)
	{
		if (Remaining <= 0)
		{
			break;
		}

		Remaining -= Inventory->AddToExistingStacks(Item, Remaining);
	}

	for (URafInventoryComponent* const Inventory : Inventories)
	{
		if (Remaining <= 0)
		{
			break;
		}

		Remaining -= Inventory->AddToEmptySlots(Item, Remaining);
	}

	return Count - Remaining;
}
