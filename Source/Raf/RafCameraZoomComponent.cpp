#include "RafCameraZoomComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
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
	ThirdPersonBoomLocation = CameraBoom->GetRelativeLocation();

	Camera = GetOwner()->FindComponentByClass<UCameraComponent>();
	if (Camera)
	{
		ThirdPersonCameraLocation = Camera->GetRelativeLocation();
	}
}

void URafCameraZoomComponent::Zoom(float Steps)
{
	if (!CameraBoom)
	{
		return;
	}
	TargetDistance = FMath::Clamp(TargetDistance - Steps * StepDistance, MinDistance, FMath::Max(MinDistance, MaxDistance));
	SetFirstPerson(TargetDistance <= 0.f);
	SetComponentTickEnabled(true);
}

void URafCameraZoomComponent::SetFirstPerson(bool bNewFirstPerson)
{
	if (bFirstPerson == bNewFirstPerson)
	{
		return;
	}
	bFirstPerson = bNewFirstPerson;

	// the pawn's eyes, where the interaction trace starts, so Interact aims at the screen center. The camera's own
	// offset goes too: in third person it can sit over a shoulder
	const APawn* const Pawn = Cast<APawn>(GetOwner());
	const FVector EyeLocation(0.0, 0.0, Pawn ? Pawn->BaseEyeHeight : 0.0);
	CameraBoom->SetRelativeLocation(bFirstPerson ? EyeLocation : ThirdPersonBoomLocation);
	if (Camera)
	{
		Camera->SetRelativeLocation(bFirstPerson ? FVector::ZeroVector : ThirdPersonCameraLocation);
	}

	// hidden only in the player's own view, and its shadow stays
	if (const ACharacter* const Character = Cast<ACharacter>(GetOwner()))
	{
		if (USkeletalMeshComponent* const Mesh = Character->GetMesh())
		{
			Mesh->SetOwnerNoSee(bFirstPerson);
			Mesh->SetCastHiddenShadow(bFirstPerson);
		}
	}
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
