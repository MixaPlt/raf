#include "RafSaveComponent.h"
#include "RafSaveSubsystem.h"
#include "GameFramework/Actor.h"

URafSaveComponent::URafSaveComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool URafSaveComponent::IsPlacedInLevel() const
{
	// loaded with a level: World Partition cells and PIE's copies of a level are both flagged as net startup actors
	const AActor* const Owner = GetOwner();
	return Owner && (Owner->IsNetStartupActor() || Owner->HasAnyFlags(RF_WasLoaded));
}

FRafSaveId URafSaveComponent::GetSaveId() const
{
	if (IsPlacedInLevel())
	{
		return FRafSaveId::ForPlaced(GetOwner()->GetFName());
	}

	return FRafSaveId::ForSpawned(SpawnedId);
}

void URafSaveComponent::BeginPlay()
{
	Super::BeginPlay();

	// only the server saves
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	// a respawned actor gets its saved ID right after spawning, which replaces this one
	if (!IsPlacedInLevel() && !SpawnedId.IsValid())
	{
		SpawnedId = FGuid::NewGuid();
	}

	if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
	{
		Saves->RegisterSaveComponent(*this);
	}
}

void URafSaveComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const AActor* const Owner = GetOwner();
	if (Owner && Owner->HasAuthority())
	{
		if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
		{
			// only a destroyed actor is gone for good: the others end with their level or the session
			Saves->UnregisterSaveComponent(*this, EndPlayReason == EEndPlayReason::Destroyed);
		}
	}

	Super::EndPlay(EndPlayReason);
}
