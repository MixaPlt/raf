#include "RafMegastructure.h"
#include "Raf.h"
#include "RafSaveComponent.h"
#include "RafSaveSubsystem.h"
#include "RafWorldGenerator.h"
#include "Components/SceneComponent.h"
#include "Net/UnrealNetwork.h"

ARafMegastructure::ARafMegastructure()
{
	PrimaryActorTick.bCanEverTick = false;

	// every client gets every megastructure, with its state; there are few, and they never move
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);

	// Movable, like everything attached to it, so a subclass may move its parts during play
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}

void ARafMegastructure::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ARafMegastructure, Region, COND_InitialOnly);
}

void ARafMegastructure::WriteState(FRafMegastructureState& OutState)
{
	OutState.Region = Region;
	URafSaveSubsystem::WriteActorState(*this, OutState.Fields, OutState.Objects);
}

void ARafMegastructure::ReadState(const FRafMegastructureState& State)
{
	URafSaveSubsystem::ReadActorState(*this, State.Fields, State.Objects);
}

void ARafMegastructure::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !bPlanned)
	{
		return;
	}

	// The generator saves it and everything attached to it, containers with a Raf Save of their own included, so the
	// world save keeps no record of them. One on the megastructure itself would bring back a second one each load.
	if (URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(this))
	{
		SaveSubsystem->RegisterSavedByOther(*this);
	}
	if (FindComponentByClass<URafSaveComponent>())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s has a Raf Save, but the world generator saves megastructures by region, so the world save leaves it out. Remove it."), *GetName());
	}

	// rock inside the structure shows when it doesn't fit its pocket, so say so
	const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(GetWorld());
	const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
	if (!Field.IsValid())
	{
		return;
	}
	const TSharedRef<const FRafMegastructures::FRegion> Plan = Field->GetCaves().GetMegastructures().GetRegion(Region);
	if (!Plan->HasRoom())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s stands in megastructure region (%d, %d, %d), which the plan gives no room."), *GetName(), Region.X, Region.Y, Region.Z);
		return;
	}
	const FRafMegastructures::FRoom& Room = Plan->Room;
	const FBox Pocket(Room.Center - Room.PocketHalfSize - FVector(1.0), Room.Center + Room.PocketHalfSize + FVector(1.0));
	const FBox Bounds = GetComponentsBoundingBox(true);
	if (Bounds.IsValid && !(Pocket.IsInsideOrOn(Bounds.Min) && Pocket.IsInsideOrOn(Bounds.Max)))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s (%.0f x %.0f x %.0f m) doesn't fit its pocket (%.0f x %.0f x %.0f m), so rock shows inside it. Make Megastructure Pocket Size bigger."),
			*GetName(), Bounds.GetSize().X / 100.0, Bounds.GetSize().Y / 100.0, Bounds.GetSize().Z / 100.0,
			Room.PocketHalfSize.X / 50.0, Room.PocketHalfSize.Y / 50.0, Room.PocketHalfSize.Z / 50.0);
	}
}

void ARafMegastructure::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URafSaveSubsystem* const SaveSubsystem = (HasAuthority() && bPlanned) ? URafSaveSubsystem::Get(this) : nullptr)
	{
		SaveSubsystem->UnregisterSavedByOther(*this);
	}

	Super::EndPlay(EndPlayReason);
}

void ARafMegastructure::NotifyStateChanged()
{
	if (!HasAuthority())
	{
		return;
	}
	if (ARafWorldGenerator* const Generator = bPlanned ? ARafWorldGenerator::Find(GetWorld()) : nullptr)
	{
		Generator->StoreMegastructureState(*this);
	}
	ForceNetUpdate();
}
