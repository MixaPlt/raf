#include "RafLadderComponent.h"
#include "RafCharacterMovementComponent.h"
#include "RafInteractorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Character.h"

URafLadderComponent::URafLadderComponent()
{
	PromptText = NSLOCTEXT("RafClimbing", "ClimbLadder", "climb ladder");
}

FVector URafLadderComponent::GetClimbLocation(float FeetHeight, float CapsuleHalfHeight, float CapsuleRadius) const
{
	// the capsule hangs just off the wall the ladder is on, so a climber of any width fits without scraping it
	constexpr float Clearance = 3.0f;
	return GetComponentLocation() + GetForwardVector() * (CapsuleRadius + Clearance) + GetUpVector() * (FeetHeight + CapsuleHalfHeight);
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
