#include "RafPropellerComponent.h"
#include "RafThrusterComponent.h"
#include "GameFramework/Actor.h"
#include "Raf.h"

URafPropellerComponent::URafPropellerComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;

	// players stand on and aim at it like the attachment's other meshes
	SetCollisionProfileName(TEXT("VehiclePassenger"));
	SetGenerateOverlapEvents(false);
}

URafThrusterComponent* URafPropellerComponent::GetThruster() const
{
	// stays inside the propeller's actor, as part switches do
	const AActor* const Owner = GetOwner();
	for (USceneComponent* Component = GetAttachParent(); Component && Component->GetOwner() == Owner; Component = Component->GetAttachParent())
	{
		if (URafThrusterComponent* const Found = Cast<URafThrusterComponent>(Component))
		{
			return Found;
		}
	}

	return nullptr;
}

void URafPropellerComponent::BeginPlay()
{
	Super::BeginPlay();

	Thruster = GetThruster();
	if (!Thruster)
	{
		UE_LOG(LogRaf, Warning, TEXT("Propeller '%s' on '%s' has no thruster above it, so it won't spin. Attach it under the thruster or one of its meshes."),
			*GetName(), *GetNameSafe(GetOwner()));
	}

	if (!Thruster || GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
	}
}

void URafPropellerComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const float ThrustFraction = Thruster ? Thruster->GetThrustFraction() : 0.0f;

	// the angle isn't shared between machines, so an unseen propeller can skip turning
	if (ThrustFraction == 0.0f || !WasRecentlyRendered())
	{
		return;
	}

	// revolutions per minute to radians per second: x 2 pi / 60
	const float Angle = MaxSpeed * ThrustFraction * DeltaTime * UE_TWO_PI / 60.0f;
	AddLocalRotation(FQuat(FVector::XAxisVector, Angle));
}
