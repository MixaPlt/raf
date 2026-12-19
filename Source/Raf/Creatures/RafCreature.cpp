#include "RafCreature.h"
#include "RafCreatureAIController.h"
#include "RafCreatureLeapComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

ARafCreature::ARafCreature()
{
	// the infection form's size; a Blueprint sets its own
	GetCapsuleComponent()->InitCapsuleSize(20.0f, 20.0f);

	// it senses from just above its body, not from a person's eye height
	BaseEyeHeight = 10.0f;

	AIControllerClass = ARafCreatureAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// it faces where it walks, and its leap turns it toward the target
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* const Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.0f, 720.0f, 0.0f);
	Movement->MaxWalkSpeed = 400.0f;
	Movement->MaxStepHeight = 15.0f;

	// a leap is a committed arc
	Movement->AirControl = 0.0f;

	// its animation only shows, so it runs only where someone sees the creature
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	Leap = CreateDefaultSubobject<URafCreatureLeapComponent>(TEXT("Leap"));
}
