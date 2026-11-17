#include "RafMegastructure.h"
#include "Raf.h"
#include "RafSaveable.h"
#include "RafWorldGenerator.h"
#include "RafWorldSaveGame.h"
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

void ARafMegastructure::WriteState(FRafMegastructureState& OutState) const
{
	OutState.Region = Region;
	OutState.Parts.Reset();
	TInlineComponentArray<UActorComponent*> Components(this);
	for (const UActorComponent* Component : Components)
	{
		if (Component && URafWorldSaveGame::HasSaveGameFields(Component->GetClass()))
		{
			FRafMegastructurePartState& Part = OutState.Parts.AddDefaulted_GetRef();
			Part.Component = Component->GetName();
			URafWorldSaveGame::WriteFields(*Component, Part.Fields);
		}
	}

	// by name, so the same state always comes out the same, whatever order the components were made in
	OutState.Parts.Sort([](const FRafMegastructurePartState& A, const FRafMegastructurePartState& B) { return A.Component < B.Component; });
}

bool ARafMegastructure::ReadState(const FRafMegastructureState& State)
{
	bool bReadAll = true;
	TInlineComponentArray<UActorComponent*> Components(this);
	TArray<UActorComponent*> Restored;
	for (const FRafMegastructurePartState& Part : State.Parts)
	{
		UActorComponent* const* Found = Components.FindByPredicate([&Part](const UActorComponent* Component) { return Component && Component->GetName() == Part.Component; });
		if (!Found)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s has no component %s, so its saved state was dropped."), *GetName(), *Part.Component);
			bReadAll = false;
			continue;
		}
		if (URafWorldSaveGame::ReadFields(**Found, Part.Fields))
		{
			Restored.Add(*Found);
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("%s couldn't read the saved state of its component %s."), *GetName(), *Part.Component);
			bReadAll = false;
		}
	}

	// the load hooks, the actor first, as the world save runs them
	if (GetClass()->ImplementsInterface(URafSaveable::StaticClass()))
	{
		IRafSaveable::Execute_OnRafLoaded(this);
	}
	for (UActorComponent* const Component : Restored)
	{
		if (Component->GetClass()->ImplementsInterface(URafSaveable::StaticClass()))
		{
			IRafSaveable::Execute_OnRafLoaded(Component);
		}
	}
	return bReadAll;
}

void ARafMegastructure::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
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

void ARafMegastructure::NotifyStateChanged()
{
	if (!HasAuthority())
	{
		return;
	}
	if (ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(GetWorld()))
	{
		Generator->StoreMegastructureState(*this);
	}
	ForceNetUpdate();
}
