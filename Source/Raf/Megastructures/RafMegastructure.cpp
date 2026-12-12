#include "RafMegastructure.h"
#include "RafSaveSubsystem.h"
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

	// Dormant after it reaches each client, with its mounts, until Force Net Update wakes it, as Notify State Changed
	// and a toggle's Set Is On do. Not dormant from the start: a placed one's mounts are made at play.
	NetDormancy = DORM_DormantAll;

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

void ARafMegastructure::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority() || !bPlanned)
	{
		return;
	}

	// The generator saves it and everything attached to it, containers with a Raf Save of their own included, so the
	// world save keeps no record of them. That leaves out a Raf Save on the megastructure itself, which a class has
	// for the copies placed in a level by hand.
	if (URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(this))
	{
		SaveSubsystem->RegisterSavedByOther(*this);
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
	OnStateChanged.Broadcast(*this);
	ForceNetUpdate();
}
