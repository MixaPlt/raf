#pragma once

#include "CoreMinimal.h"
#include "RafInteractableComponent.h"
#include "RafLadderComponent.generated.h"

class URafCharacterMovementComponent;

/**
 *  A ladder characters climb. Players get on by looking at it and pressing Interact, climb with forward and back, and
 *  get off past the top, at the foot or with Jump. The climbing itself is URafCharacterMovementComponent's.
 *
 *  Put it at the ladder's foot, with X pointing out toward the climber and Z up the ladder, under what players aim at:
 *  rungs are thin, so usually a box with the InteractionVolume preset over the ladder. Climbers move with the first
 *  primitive it's attached under, so a ladder on a vehicle carries them along. Its actor must replicate.
 *  raf.Climbing.Debug draws each ladder and its climbers.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafLadderComponent : public URafInteractableComponent
{
	GENERATED_BODY()

public:

	/** How high climbers' feet go, from the foot up along Z: the height of the landing at the top */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ladder", meta=(ClampMin="0", Units="cm"))
	float Height = 300.0f;

	/** How far out along X a climber's capsule center hangs */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ladder", meta=(ClampMin="0", Units="cm"))
	float StandOffDistance = 45.0f;

	/** How far past the ladder, against X, a climber who gets off at the top stands on the landing */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ladder", meta=(ClampMin="0", Units="cm"))
	float TopExitDistance = 60.0f;

	/** Constructor */
	URafLadderComponent();

	/** Returns where a climber's capsule center is with its feet FeetHeight up the ladder */
	FVector GetClimbLocation(float FeetHeight, float CapsuleHalfHeight) const;

	/** Returns where the capsule center of a climber who gets off at the top ends up: just above the landing */
	FVector GetTopExitLocation(float CapsuleHalfHeight) const;

	/** Returns the primitive climbers move with: the first one the ladder is attached under, or null */
	UPrimitiveComponent* GetClimbBase() const;

	/** Returns whether raf.Climbing.Debug is on */
	static bool IsDebugDrawEnabled();

	//~ Begin IRafInteractable
	/** True while the interactor's character could get on: walking, falling or swimming */
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	/** Empty while the interactor's character climbs, which hides every ladder from it */
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	/** Gets the interactor's character on in its next move, which the server repeats */
	virtual bool InteractLocally_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	/** Draws the ladder for raf.Climbing.Debug */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:

	/** Returns the movement component of the interactor's character, or null */
	static URafCharacterMovementComponent* GetClimberMovement(const URafInteractorComponent* Interactor);
};
