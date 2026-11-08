#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehiclePassengerComponent.generated.h"

class ACharacter;
class ARafVehicle;
class UCharacterMovementComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRafVehicleChangedSignature, ARafVehicle*, NewVehicle, ARafVehicle*, OldVehicle);

/** Character movement settings that change while aboard a vehicle */
struct FRafPassengerMovementSettings
{
	bool bStayBasedInAir = false;
	float StayBasedInAirHeight = 0.0f;
	bool bBaseOnAttachmentRoot = false;
	bool bBasedMovementIgnorePhysicsBase = false;

	/** Reads the settings from a movement component */
	static FRafPassengerMovementSettings From(const UCharacterMovementComponent& Movement);

	/** Writes the settings to a movement component */
	void ApplyTo(UCharacterMovementComponent& Movement) const;
};

/**
 *  Lets a character board ARafVehicle actors.
 *  While aboard, the character stays based on the vehicle when jumping or falling, so it keeps
 *  moving with the vehicle instead of being left behind. Vehicles call EnterVehicle and
 *  ExitVehicle from their boarding volume, and the character's own movement settings come back
 *  when it leaves.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafVehiclePassengerComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called when the character boards a vehicle, moves to another one, or leaves (NewVehicle is null) */
	UPROPERTY(BlueprintAssignable, Category="Vehicle")
	FRafVehicleChangedSignature OnVehicleChanged;

	/** Constructor */
	URafVehiclePassengerComponent();

	/** Returns the vehicle the character is aboard, or null */
	UFUNCTION(BlueprintPure, Category="Vehicle")
	ARafVehicle* GetVehicle() const;

	/** Binds the character to the vehicle. Called by the vehicle when the character enters its boarding volume. */
	void EnterVehicle(ARafVehicle* Vehicle);

	/** Releases the character from the vehicle. Called by the vehicle when the character leaves its boarding volume. */
	void ExitVehicle(ARafVehicle* Vehicle);

protected:

	/** Restores the character's movement settings */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Returns the owning character */
	ACharacter* GetCharacter() const;

	/** Returns the owning character's movement component */
	UCharacterMovementComponent* GetCharacterMovement() const;

	/** Lets an airborne character go with the vehicle's velocity, the way the engine does when it drops a base in the air */
	void ReleaseFromVehicleBase(ACharacter& Character, const ARafVehicle& Vehicle) const;

	/** Returns another vehicle whose boarding volume the character is still inside */
	ARafVehicle* FindOtherOverlappingVehicle(const ARafVehicle* Excluded) const;

	/** Puts back the character's own movement settings */
	void RestoreMovementSettings();

	/** Vehicle the character is aboard */
	TWeakObjectPtr<ARafVehicle> CurrentVehicle;

	/** The character's own movement settings, saved when it boarded */
	FRafPassengerMovementSettings SavedMovementSettings;

	/** True while SavedMovementSettings holds settings that still need restoring */
	bool bHasSavedMovementSettings = false;
};
