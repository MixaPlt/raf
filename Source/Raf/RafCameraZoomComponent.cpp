#include "RafCameraZoomComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Raf.h"

URafCameraZoomComponent::URafCameraZoomComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URafCameraZoomComponent::BeginPlay()
{
	Super::BeginPlay();

	CameraBoom = GetOwner()->FindComponentByClass<USpringArmComponent>();
	if (!CameraBoom)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: no spring arm on %s, so the camera can't zoom"), *GetName(), *GetNameSafe(GetOwner()));
		return;
	}
	TargetDistance = CameraBoom->TargetArmLength;
}

void URafCameraZoomComponent::Zoom(float Steps)
{
	if (!CameraBoom)
	{
		return;
	}
	TargetDistance = FMath::Clamp(TargetDistance - Steps * StepDistance, MinDistance, FMath::Max(MinDistance, MaxDistance));
	SetComponentTickEnabled(true);
}

void URafCameraZoomComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!CameraBoom)
	{
		SetComponentTickEnabled(false);
		return;
	}

	const float Current = CameraBoom->TargetArmLength;
	const float Alpha = SmoothingTime > 0.f ? 1.f - FMath::Exp(-DeltaTime / SmoothingTime) : 1.f;
	float NewDistance = FMath::Lerp(Current, TargetDistance, Alpha);
	if (FMath::IsNearlyEqual(NewDistance, TargetDistance, 0.5f))
	{
		NewDistance = TargetDistance;
		SetComponentTickEnabled(false);
	}
	CameraBoom->TargetArmLength = NewDistance;
}
