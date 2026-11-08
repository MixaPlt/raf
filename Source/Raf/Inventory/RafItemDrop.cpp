#include "RafItemDrop.h"
#include "RafInteractionLibrary.h"
#include "RafInteractorComponent.h"
#include "RafInventoryUserComponent.h"
#include "RafItemDefinition.h"
#include "RafSaveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

const FName ARafItemDrop::CollisionProfileName(TEXT("ItemDrop"));

namespace RafItemDropPrivate
{
	/** Radius assumed for a drop whose item has no drop mesh */
	constexpr float FallbackDropRadius = 10.0f;
}

ARafItemDrop::ARafItemDrop()
{
	PrimaryActorTick.bCanEverTick = false;

	// clients see drops spawn, move and disappear through replication
	bReplicates = true;
	SetReplicatingMovement(true);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(CollisionProfileName);
	Mesh->SetSimulatePhysics(true);
	Mesh->SetCanEverAffectNavigation(false);

	// drops are small and tossed, so keep them from tunnelling through thin floors, and stop round ones rolling away forever
	Mesh->BodyInstance.bUseCCD = true;
	Mesh->BodyInstance.AngularDamping = 1.0f;

	// the world save keeps what the drop holds and where it lies, and spawns dropped ones again
	Save = CreateDefaultSubobject<URafSaveComponent>(TEXT("Save"));
}

ARafItemDrop* ARafItemDrop::SpawnDrop(UWorld* World, TSubclassOf<ARafItemDrop> DropClass, const FRafItemStack& Stack, const FTransform& Transform, const FVector& Velocity, APawn* DroppedBy)
{
	if (!World || World->GetNetMode() == NM_Client || Stack.IsEmpty())
	{
		return nullptr;
	}

	UClass* const Class = DropClass ? DropClass.Get() : ARafItemDrop::StaticClass();

	// deferred, so the item is set before construction shows its mesh
	ARafItemDrop* const Drop = World->SpawnActorDeferred<ARafItemDrop>(Class, Transform, nullptr, DroppedBy, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Drop)
	{
		return nullptr;
	}

	Drop->Item = Stack;
	Drop->FinishSpawning(Transform);

	// the physics body exists once spawning finished
	Drop->Mesh->SetPhysicsLinearVelocity(Velocity);
	return Drop;
}

float ARafItemDrop::GetDropRadius(const URafItemDefinition* Item)
{
	const UStaticMesh* const DropMesh = Item ? Item->DropMesh.Get() : nullptr;
	if (!DropMesh)
	{
		return RafItemDropPrivate::FallbackDropRadius;
	}

	return DropMesh->GetBounds().SphereRadius * Item->DropMeshScale.GetAbsMax();
}

void ARafItemDrop::SetItem(const FRafItemStack& NewItem)
{
	if (!HasAuthority())
	{
		return;
	}

	if (NewItem.IsEmpty())
	{
		Destroy();
		return;
	}

	Item = NewItem;

	// the host's own player sees the change here; clients get OnRep_Item
	ApplyItemVisuals();
	ForceNetUpdate();
}

bool ARafItemDrop::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	if (Item.IsEmpty() || !Interactor)
	{
		return false;
	}

	// the interactor's own inventories replicate to its player, so the prompt greys out when nothing fits
	const AActor* const InteractorOwner = Interactor->GetOwner();
	const URafInventoryUserComponent* const User = InteractorOwner ? InteractorOwner->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
	return User && User->GetRoomFor(Item.Item) > 0;
}

FRafInteractionPrompt ARafItemDrop::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	FRafInteractionPrompt Prompt;
	if (Item.IsEmpty())
	{
		return Prompt;
	}

	const FText ItemName = Item.Item->GetDisplayName();
	Prompt.ActionText = Item.Count > 1
		? FText::Format(NSLOCTEXT("RafInventory", "PickUpStackPrompt", "pick up {0} x{1}"), ItemName, FText::AsNumber(Item.Count))
		: FText::Format(NSLOCTEXT("RafInventory", "PickUpPrompt", "pick up {0}"), ItemName);

	return Prompt;
}

void ARafItemDrop::Interact_Implementation(URafInteractorComponent* Interactor)
{
	if (!HasAuthority() || Item.IsEmpty() || !Interactor)
	{
		return;
	}

	AActor* const InteractorOwner = Interactor->GetOwner();
	URafInventoryUserComponent* const User = InteractorOwner ? InteractorOwner->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
	if (!User)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s can't pick up %s: it has no inventory user"), *GetNameSafe(InteractorOwner), *Item.ToString());
		return;
	}

	const int32 Added = User->AddToOwnInventories(Item.Item, Item.Count);
	if (Added <= 0)
	{
		UE_LOG(LogRaf, Log, TEXT("%s has no room for %s"), *GetNameSafe(InteractorOwner), *Item.ToString());
		return;
	}

	UE_LOG(LogRaf, Log, TEXT("%s picked up %d of %s from %s"), *GetNameSafe(InteractorOwner), Added, *Item.ToString(), *GetName());

	// whatever didn't fit stays on the ground
	SetItem(FRafItemStack(Item.Item, Item.Count - Added));
}

void ARafItemDrop::BeginFocus_Implementation(URafInteractorComponent* Interactor)
{
	// with split screen, several local players can look at the same drop
	++LocalFocusCount;

	if (LocalFocusCount == 1)
	{
		URafInteractionLibrary::SetHighlighted(this, true, HighlightStencilValue);
	}
}

void ARafItemDrop::EndFocus_Implementation(URafInteractorComponent* Interactor)
{
	if (LocalFocusCount == 0)
	{
		return;
	}

	--LocalFocusCount;

	if (LocalFocusCount == 0)
	{
		URafInteractionLibrary::SetHighlighted(this, false, HighlightStencilValue);
	}
}

void ARafItemDrop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ARafItemDrop, Item);
}

void ARafItemDrop::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	ApplyItemVisuals();
}

void ARafItemDrop::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	if (HasAuthority())
	{
		if (Item.IsEmpty())
		{
			UE_LOG(LogRaf, Warning, TEXT("Item drop '%s' holds nothing. Set its Item in the details."), *GetName());
		}
		else if (!Item.Item->DropMesh)
		{
			UE_LOG(LogRaf, Warning, TEXT("Item drop '%s' is invisible: item '%s' has no Drop Mesh"), *GetName(), *GetNameSafe(Item.Item));
		}
	}
#endif
}

void ARafItemDrop::OnRep_Item()
{
	ApplyItemVisuals();
}

void ARafItemDrop::OnRafLoaded_Implementation()
{
	if (!HasAuthority())
	{
		return;
	}

	// the item asset was renamed or deleted since the save, so the stack came back empty
	if (Item.IsEmpty())
	{
		UE_LOG(LogRaf, Warning, TEXT("Item drop '%s' was saved holding an item that no longer exists, so it's removed"), *GetName());
		Destroy();
		return;
	}

	// the host's own player sees the restored item here; clients get OnRep_Item
	ApplyItemVisuals();
	ForceNetUpdate();
}

void ARafItemDrop::ApplyItemVisuals()
{
	const URafItemDefinition* const Definition = Item.Item;
	UStaticMesh* const NewMesh = Definition ? Definition->DropMesh.Get() : nullptr;
	if (Mesh->GetStaticMesh() != NewMesh)
	{
		Mesh->SetStaticMesh(NewMesh);
	}

	// the mesh is the root, so this is the drop's scale; placeholder meshes rely on it
	const FVector NewScale = Definition ? Definition->DropMeshScale : FVector::OneVector;
	if (!Mesh->GetComponentScale().Equals(NewScale))
	{
		Mesh->SetWorldScale3D(NewScale);
	}
}
