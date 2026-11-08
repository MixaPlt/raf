#include "RafThrusterComponent.h"
#include "Net/UnrealNetwork.h"

const FName URafThrusterComponent::InputThrottle(TEXT("Throttle"));

void URafThrusterComponent::GetInputs(FRafVehiclePartInputs& OutInputs) const
{
	Super::GetInputs(OutInputs);

	OutInputs.Add({ InputThrottle, DefaultThrottle, bCanReverse ? -1.0f : 0.0f, 1.0f });
}

void URafThrusterComponent::UpdatePart(float DeltaTime)
{
	const bool bWorking = IsOn() && !IsBroken();
	const float TargetThrust = bWorking ? GetInputValue(InputThrottle) : 0.0f;

	// ramp towards the target at a steady rate, so starting and stopping takes SpoolTime
	const float MaxChange = SpoolTime > 0.0f ? DeltaTime / SpoolTime : 2.0f;
	const float NewThrust = FMath::Clamp(TargetThrust, ThrustFraction - MaxChange, ThrustFraction + MaxChange);

	if (NewThrust != ThrustFraction)
	{
		ThrustFraction = NewThrust;
		OnThrustChanged.Broadcast(ThrustFraction);
	}
}

FVector URafThrusterComponent::GetForce() const
{
	// no on/off or health check: the server already ramps the thrust down to 0, and clients follow that ramp
	return GetForwardVector() * MaxThrust * ThrustFraction;
}

void URafThrusterComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafThrusterComponent, ThrustFraction);
}

void URafThrusterComponent::OnRep_ThrustFraction()
{
	OnThrustChanged.Broadcast(ThrustFraction);
}

void URafThrusterComponent::OnRafLoaded_Implementation()
{
	Super::OnRafLoaded_Implementation();

	OnThrustChanged.Broadcast(ThrustFraction);
}
