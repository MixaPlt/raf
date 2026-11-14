#include "RafVehiclePassengerComponent.h"
#include "RafVehicle.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Raf.h"

namespace RafVehiclePassengerPrivate
{
	/** Returns "[host]" or "[client]", so the log shows which machine reported */
	const TCHAR* GetNetTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}
}

URafVehiclePassengerComponent::URafVehiclePassengerComponent()
{
	// after movement and physics, so a frame's corrections, replays and post-physics releases have all settled and a
	// change is reported once
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

ARafVehicle* URafVehiclePassengerComponent::GetVehicle() const
{
	return ARafVehicle::FindVehicleRiddenBy(Cast<ACharacter>(GetOwner()));
}

void URafVehiclePassengerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	ARafVehicle* const Vehicle = GetVehicle();
	ARafVehicle* const OldVehicle = ReportedVehicle.Get();
	if (Vehicle == OldVehicle && bReportedRiding == (Vehicle != nullptr))
	{
		return;
	}

	ReportedVehicle = Vehicle;
	bReportedRiding = Vehicle != nullptr;

	const TCHAR* const NetTag = RafVehiclePassengerPrivate::GetNetTag(GetWorld());
	if (Vehicle)
	{
		UE_LOG(LogRaf, Log, TEXT("%s %s rides %s"), NetTag, *GetNameSafe(GetOwner()), *Vehicle->GetName());
	}
	else
	{
		UE_LOG(LogRaf, Log, TEXT("%s %s stopped riding %s"), NetTag, *GetNameSafe(GetOwner()), OldVehicle ? *OldVehicle->GetName() : TEXT("a vehicle that's gone"));
	}

	OnVehicleChanged.Broadcast(Vehicle, OldVehicle);
}
