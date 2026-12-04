#pragma once

#include "CoreMinimal.h"
#include "RafInteractableComponent.h"
#include "RafVehicleControl.h"
#include "RafVehicleSeatComponent.generated.h"

class ACharacter;

/**
 *  A place aboard a vehicle that one character takes with Interact and leaves with Interact. With a Control Id it's
 *  a helm: while seated, the player's movement keys set its outputs (Forward, Right, Up), which the vehicle's links
 *  carry to parts. Without one it's a plain seat.
 *
 *  Put it where the character's feet go, X the way it faces and Z up, under what players aim at. The character
 *  stays the player's pawn: URafCharacterMovementComponent holds it at the seat, based on what the seat is attached
 *  to, so it keeps riding. Its actor must replicate.
 *
 *  With a Sit Height the character sits: put the component on the floor under where the hips go. The animation
 *  Blueprint fits one sitting clip to the seat. Scene components attached to the seat with a component tag say where
 *  hands and feet go: LeftHand, RightHand, LeftFoot, RightFoot, all optional.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafVehicleSeatComponent : public URafInteractableComponent, public IRafVehicleControl
{
	GENERATED_BODY()

public:

	/** Output that follows the occupant's forward (1) and back (-1) input */
	static const FName OutputForward;

	/** Output that follows the occupant's right (1) and left (-1) input */
	static const FName OutputRight;

	/** Output that follows the occupant's up (1) and down (-1) input */
	static const FName OutputUp;

	/** ID the vehicle's links use for this seat's outputs, for example Helm. Empty for a plain seat, which controls nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat")
	FName ControlId;

	/** Height of the seat's top, where the hips rest, above the component. 0 for a place to stand, like a console. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(ClampMin="0", Units="cm"))
	float SitHeight = 0.0f;

	/** Where the occupant's feet go when it stands up, from the component and along its axes. Put it clear of the seat's collision. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Seat", meta=(Units="cm"))
	FVector ExitOffset = FVector::ZeroVector;

	/** Prompt the occupant sees, for example "stand up". When empty, PromptText is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptWhenSeated;

	/** Constructor */
	URafVehicleSeatComponent();

	/** Returns where a seated character's capsule center goes */
	FVector GetSeatLocation(float CapsuleHalfHeight) const;

	/** Returns where the capsule center of a character who stands up goes */
	FVector GetExitLocation(float CapsuleHalfHeight) const;

	/** Returns where a seated character's hand or foot goes, in world space: the seat's child component with the component tag Target (LeftHand, RightHand, LeftFoot, RightFoot). False when the seat has none. */
	UFUNCTION(BlueprintPure, Category="Seat")
	bool GetPoseTarget(FName Target, FTransform& OutTransform) const;

	/** Whether the seat's pose target Target also has the component tag Tag, such as a hand pose's name (Grip, Flat) */
	UFUNCTION(BlueprintPure, Category="Seat")
	bool PoseTargetHasTag(FName Target, FName Tag) const;

	/** Server only: puts a character in the seat, or empties it with null. URafVehicleSeatUserComponent calls it. */
	void SetOccupant(ACharacter* NewOccupant);

	/** Server only: sets the outputs from the occupant's input: X forward, Y right, Z up, each -1 to 1 */
	void SetInput(const FVector& NewInput);

	//~ Begin IRafInteractable
	/** True for the occupant, and for a character that could sit while the seat is free */
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	/** Server: seats the interactor's character, or lets the occupant stand up */
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	//~ Begin IRafVehicleControl
	virtual FName GetControlId() const override { return ControlId; }
	virtual void GetOutputs(TArray<FName>& OutOutputs) const override;
	virtual bool GetOutputValue(FName Output, float& OutValue) const override;
	//~ End IRafVehicleControl

	/** Replicates the occupant */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Server: lets the occupant go when the seat goes away */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Returns the seat's child component with the component tag Target, or null */
	const USceneComponent* FindPoseTarget(FName Target) const;

	/** Character in the seat. Replicated, so every machine greys the prompt out while it's taken. */
	UPROPERTY(Replicated)
	TObjectPtr<ACharacter> Occupant;

	/** Server: the occupant's input: X forward, Y right, Z up */
	FVector Input = FVector::ZeroVector;
};
