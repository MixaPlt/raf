#include "RafLadderComponent.h"
#include "RafCharacterMovementComponent.h"
#include "RafInteractorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

namespace RafLadderPrivate
{
	TAutoConsoleVariable<bool> CVarDebugClimbing(
		TEXT("raf.Climbing.Debug"),
		false,
		TEXT("Draws, from this machine's state, each ladder's climbing line and top exit, and each climber's ladder and movement mode."));

	/** Capsule the ladder drawing assumes: the player character's */
	constexpr float DebugCapsuleHalfHeight = 96.0f;
	constexpr float DebugCapsuleRadius = 42.0f;
}

URafLadderComponent::URafLadderComponent()
{
	PromptText = NSLOCTEXT("RafClimbing", "ClimbLadder", "climb ladder");

#if ENABLE_DRAW_DEBUG
	// only for raf.Climbing.Debug
	PrimaryComponentTick.bCanEverTick = true;
#endif
}

FVector URafLadderComponent::GetClimbLocation(float FeetHeight, float CapsuleHalfHeight) const
{
	return GetComponentLocation() + GetForwardVector() * StandOffDistance + GetUpVector() * (FeetHeight + CapsuleHalfHeight);
}

FVector URafLadderComponent::GetTopExitLocation(float CapsuleHalfHeight) const
{
	// a little above the landing, so the capsule glides over its edge instead of catching on it
	constexpr float Clearance = 2.0f;
	return GetComponentLocation() - GetForwardVector() * TopExitDistance + GetUpVector() * (Height + CapsuleHalfHeight + Clearance);
}

UPrimitiveComponent* URafLadderComponent::GetClimbBase() const
{
	for (USceneComponent* Parent = GetAttachParent(); Parent; Parent = Parent->GetAttachParent())
	{
		if (UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(Parent))
		{
			return Primitive;
		}
	}
	return nullptr;
}

bool URafLadderComponent::IsDebugDrawEnabled()
{
	return RafLadderPrivate::CVarDebugClimbing.GetValueOnGameThread();
}

URafCharacterMovementComponent* URafLadderComponent::GetClimberMovement(const URafInteractorComponent* Interactor)
{
	const ACharacter* const Character = Interactor ? Cast<ACharacter>(Interactor->GetOwner()) : nullptr;
	return Character ? Cast<URafCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
}

bool URafLadderComponent::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	const URafCharacterMovementComponent* const Movement = GetClimberMovement(Interactor);
	return Super::CanInteract_Implementation(Interactor) && Movement && Movement->CanStartClimbing();
}

FRafInteractionPrompt URafLadderComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	// a climber sees no ladder prompt at all, not even a greyed-out one (the user's call)
	const URafCharacterMovementComponent* const Movement = GetClimberMovement(Interactor);
	return Movement && Movement->IsClimbing() ? FRafInteractionPrompt() : Super::GetInteractionPrompt_Implementation(Interactor);
}

bool URafLadderComponent::InteractLocally_Implementation(URafInteractorComponent* Interactor)
{
	// getting on is a predicted move, so a client doesn't wait a round trip: the character gets on in its next move,
	// which carries the ladder to the server
	URafCharacterMovementComponent* const Movement = GetClimberMovement(Interactor);
	if (!Movement)
	{
		return false;
	}

	Movement->RequestClimb(this);
	return true;
}

void URafLadderComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

#if ENABLE_DRAW_DEBUG
	if (!IsDebugDrawEnabled())
	{
		return;
	}

	using namespace RafLadderPrivate;
	const UWorld* const World = GetWorld();
	const FVector Foot = GetComponentLocation();

	// the ladder, the line climbers' capsule centers follow, and where they stand after getting off at the top
	DrawDebugLine(World, Foot, Foot + GetUpVector() * Height, FColor::Orange, false, -1.0f, 0, 2.0f);
	DrawDebugDirectionalArrow(World, Foot, Foot + GetForwardVector() * StandOffDistance, 10.0f, FColor::Orange, false, -1.0f, 0, 1.0f);
	DrawDebugLine(World, GetClimbLocation(0.0f, DebugCapsuleHalfHeight), GetClimbLocation(Height, DebugCapsuleHalfHeight), FColor::Yellow, false, -1.0f, 0, 1.0f);
	DrawDebugCapsule(World, GetTopExitLocation(DebugCapsuleHalfHeight), DebugCapsuleHalfHeight, DebugCapsuleRadius, FQuat::Identity, FColor::Green);
#endif
}
