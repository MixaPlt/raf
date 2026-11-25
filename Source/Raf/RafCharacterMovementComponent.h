#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RafCharacterMovementComponent.generated.h"

class ARafVehicle;

/**
 *  Raf's character movement: the engine's, plus riding vehicles and swimming.
 *
 *  A character rides an ARafVehicle while its movement base is part of one: a deck, a wall or the roof, or a mesh of
 *  an attachment mounted on it. Being based on a crewmate counts as riding the crewmate's vehicle. Riding follows the
 *  movement base, which predicted movement already carries in every move, correction and replicated update, so the
 *  owning client and the server switch on the same move. When riding ends without a base change (the crewmate under a
 *  falling character stops riding), the move lets the character go as the engine would have.
 *  - Any base that's part of a vehicle becomes the vehicle's simulated hull, so a rider who leaves mid-air takes the
 *    hull's linear and angular velocity, every machine names the same base, and walking from deck to deck changes nothing.
 *  - While riding, the character stays based on the vehicle when it jumps or falls, as long as a floor of the vehicle
 *    is within the vehicle's Passenger Stay Based In Air Height below it.
 *  - Landing carries the velocity from the old base's frame into the new one, so a character that jumped off a moving
 *    vehicle doesn't lurch forward when it lands back on it.
 *
 *  ARafCharacter swaps it in and calls UpdateRiding from BaseChange, which runs for every role. raf.Vehicles.Debug
 *  draws each character's riding state. Source/Raf/Vehicles/README.md has the details.
 *
 *  A character swims, with the engine's MOVE_Swimming, while its capsule's center is in water (URafWaterSubsystem).
 *  Physics volumes are level brushes that a vehicle can't carry, so in water GetPhysicsVolume returns the subsystem's
 *  shapeless water volume, and each move on the server and the owning client starts a walking or falling character
 *  in water swimming. Source/Raf/Water/README.md has the details.
 */
UCLASS()
class URafCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:

	/** Returns the vehicle whose riding settings are applied, or null */
	ARafVehicle* GetRidingVehicle() const;

	/** Every role: applies the riding settings for the vehicle the character's movement base is part of. ARafCharacter::BaseChange calls it. */
	void UpdateRiding();

	//~ Begin UCharacterMovementComponent
	virtual void InitializeComponent() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void SetBase(FMovementBaseInterfaceData* MovementBaseInterfaceData, const FName BoneName = NAME_None, bool bNotifyActor = true) override;
	virtual void UpdateBasedMovement(float DeltaSeconds) override;
	virtual FVector GetImpartedMovementBaseVelocity() const override;
	virtual void OnTeleported() override;
	virtual APhysicsVolume* GetPhysicsVolume() const override;
	virtual float ImmersionDepth() const override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual FRotator ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const override;
	//~ End UCharacterMovementComponent

protected:

	//~ Begin UCharacterMovementComponent
	virtual void SetPostLandedPhysics(const FHitResult& Hit) override;
	//~ End UCharacterMovementComponent

private:

	/** Remembers the character's own stay-based-in-air settings, which apply while it rides nothing */
	void CaptureOwnSettings();

	/** Draws the character's riding state for raf.Vehicles.Debug */
	void DrawRidingDebug() const;

	/** Returns whether the capsule's center is in water. Asks the water subsystem at most once per frame and position. */
	bool IsCenterInWater() const;

	/** Vehicle whose riding settings are applied */
	TWeakObjectPtr<ARafVehicle> RidingVehicle;

	/** True while riding settings are applied, so a vehicle that's gone is noticed even after RidingVehicle clears itself */
	bool bRiding = false;

	/** The character's own bStayBasedInAir, as its Blueprint sets it */
	bool bOwnStayBasedInAir = false;

	/** The character's own StayBasedInAirHeight, as its Blueprint sets it */
	float OwnStayBasedInAirHeight = 0.0f;

	/** True once the character's own settings are remembered */
	bool bCapturedOwnSettings = false;

	/** True while OnTeleported runs, so the landing it ends with keeps the velocity the character had */
	bool bTeleporting = false;

	/** Frame of the last water query, for IsCenterInWater's cache */
	mutable uint64 WaterQueryFrame = MAX_uint64;

	/** Capsule center of the last water query */
	mutable FVector WaterQueryLocation = FVector::ZeroVector;

	/** Answer of the last water query */
	mutable bool bWaterQueryResult = false;
};
