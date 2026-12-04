#include "RafLadderComponent.h"
#include "RafCharacterMovementComponent.h"
#include "RafInteractorComponent.h"
#include "Components/CapsuleComponent.h"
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

bool URafLadderComponent::IsNearEnough(const ACharacter& Character, float Tolerance) const
{
	// in front or behind, in capsule widths (the user's call); the interaction's reach limits the other directions
	const double Distance = FMath::Abs(FVector::DotProduct(Character.GetActorLocation() - GetComponentLocation(), GetForwardVector()));
	return Distance <= ClimbOnDistance * 2.0f * Character.GetCapsuleComponent()->GetScaledCapsuleRadius() + Tolerance;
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
	// a climber sees no ladder prompt at all, not even a greyed-out one, nor does a character too far from the ladder
	// (the user's calls)
	const URafCharacterMovementComponent* const Movement = GetClimberMovement(Interactor);
	const ACharacter* const Character = Movement ? Movement->GetCharacterOwner() : nullptr;
	const bool bHidden = Character && (Movement->IsClimbing() || !IsNearEnough(*Character, 0.0f));
	return bHidden ? FRafInteractionPrompt() : Super::GetInteractionPrompt_Implementation(Interactor);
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
