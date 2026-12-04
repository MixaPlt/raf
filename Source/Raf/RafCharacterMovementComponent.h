#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/CharacterMovementReplication.h"
#include "RafCharacterMovementComponent.generated.h"

class ARafVehicle;
class URafLadderComponent;
class URafVehicleSeatComponent;

/** Raf's custom movement modes: the CustomMovementMode of MOVE_Custom */
UENUM(BlueprintType)
enum class ERafCustomMovementMode : uint8
{
	/** No custom mode */
	None,

	/** On a ladder (URafLadderComponent), moving along it */
	Climbing,

	/** Getting off a ladder at the top: up past the landing's edge, then onto it */
	ClimbingOff,

	/** In a vehicle seat (URafVehicleSeatComponent), held at it */
	Seated,

	/** Getting on a ladder: moving onto it, before climbing */
	ClimbingOn
};

/** A move sent to the server that also carries the ladder the player asked to get on, so the server gets on in the same move */
struct FRafCharacterNetworkMoveData : public FCharacterNetworkMoveData
{
	/** Ladder the player asked to get on in this move, or null */
	TWeakObjectPtr<URafLadderComponent> ClimbRequest;

	virtual void ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType) override;
	virtual bool Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType) override;
};

/** Holds the three moves a client sends at once, as FRafCharacterNetworkMoveData */
struct FRafCharacterNetworkMoveDataContainer : public FCharacterNetworkMoveDataContainer
{
	FRafCharacterNetworkMoveDataContainer();

	FRafCharacterNetworkMoveData RafMoveData[3];
};

/** The server's answer to a move. A correction also names the ladder the server's copy climbs, so the client's replay climbs it too. */
struct FRafCharacterMoveResponseDataContainer : public FCharacterMoveResponseDataContainer
{
	/** With a correction: the ladder the character climbs on the server, or null */
	TWeakObjectPtr<URafLadderComponent> ClimbingLadder;

	virtual void ServerFillResponseData(const UCharacterMovementComponent& CharacterMovement, const FClientAdjustment& PendingAdjustment) override;
	virtual bool Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap) override;
};

/**
 *  Raf's character movement: the engine's, plus riding vehicles, swimming and climbing ladders.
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
 *
 *  A character climbs a ladder in MOVE_Custom: ERafCustomMovementMode::ClimbingOn onto it, Climbing along it, then
 *  ClimbingOff onto the landing at the top. Getting on, climbing and getting off are all predicted moves: the move
 *  after the press carries the ladder to the server, and a correction carries it back. A climber is based on what its
 *  ladder is attached to, so it rides a vehicle's ladder. Source/Raf/Climbing/README.md has the details.
 *
 *  A character in a vehicle seat is in MOVE_Custom too, ERafCustomMovementMode::Seated: each move holds it at the seat,
 *  based on what the seat is attached to. The server decides who sits (URafVehicleSeatUserComponent), and moves enter
 *  and leave the mode from that. Standing up starts at the seat's exit, clear of its collision.
 */
UCLASS()
class URafCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:

	/** How fast a climber moves up and down a ladder */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Climbing", meta=(ClampMin="0", Units="cm/s"))
	float ClimbSpeed = 120.0f;

	/** How fast a character who got on a ladder moves onto it, from the floor or from the landing at the top */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Climbing", meta=(ClampMin="0", Units="cm/s"))
	float ClimbOnSpeed = 400.0f;

	/** How fast a climber pushing forward at the top gets off: up past the landing's edge, then onto it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Climbing", meta=(ClampMin="0", Units="cm/s"))
	float ClimbOffSpeed = 400.0f;

	/** Speed away from the ladder of a climber who lets go with Jump */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Climbing", meta=(ClampMin="0", Units="cm/s"))
	float ClimbLetGoSpeed = 200.0f;

	/** How fast a character who took a seat moves to it */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Character Movement: Seats", meta=(ClampMin="0", Units="cm/s"))
	float SeatMoveSpeed = 400.0f;

	/** Constructor. Sets up the move data that carries ladders between client and server. */
	URafCharacterMovementComponent(const FObjectInitializer& ObjectInitializer);

	/** Returns whether the character is on a ladder, getting on and off included */
	UFUNCTION(BlueprintPure, Category="Climbing")
	bool IsClimbing() const;

	/** Returns Raf's custom movement mode, or None outside MOVE_Custom. The animation Blueprint plays the climb clip only in Climbing. */
	UFUNCTION(BlueprintPure, Category="Character Movement")
	ERafCustomMovementMode GetRafCustomMovementMode() const;

	/** Returns the ladder the character climbs, or null */
	UFUNCTION(BlueprintPure, Category="Climbing")
	URafLadderComponent* GetClimbingLadder() const;

	/** Returns whether the character could get on a ladder now: walking, falling or swimming */
	bool CanStartClimbing() const;

	/** Local player's machine: gets on Ladder in the next move, which carries it to the server */
	void RequestClimb(URafLadderComponent* Ladder);

	/** Returns whether the character is held at a vehicle seat */
	UFUNCTION(BlueprintPure, Category="Seat")
	bool IsSeated() const;

	/** Server and owning client: the seat the next move sits in, or null to stand up. URafVehicleSeatUserComponent calls it. */
	void SetSeat(URafVehicleSeatComponent* NewSeat);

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
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	//~ End UCharacterMovementComponent

protected:

	//~ Begin UCharacterMovementComponent
	virtual void SetPostLandedPhysics(const FHitResult& Hit) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel) override;
	virtual bool ClientUpdatePositionAfterServerUpdate() override;
	virtual void OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection) override;
	//~ End UCharacterMovementComponent

private:

	friend class FRafSavedMove;

	/** Returns whether the character can get on Ladder now: it's enabled, the character isn't busy, and it's within interaction reach and near enough */
	bool CanGetOn(URafLadderComponent& Ladder) const;

	/** Moves a character getting on onto its ladder, then along it, and gets it off at the ends. Jump is UpdateCharacterStateBeforeMovement's. */
	void PhysClimbing(const URafLadderComponent& Ladder, float DeltaTime, int32 Iterations);

	/** At the top, while the player pushes: forward moves onto the landing and walks there, back returns to the ladder */
	void PhysClimbingOff(const URafLadderComponent& Ladder, float DeltaTime);

	/** Returns the climbing input: forward up (1) to back down (-1). ARafCharacter turns forward and back into up and down. */
	float GetClimbInput() const;

	/** Returns whether the capsule fits on the landing at the top, so a closed hatch keeps the climber on the ladder */
	bool CanClimbOffTop(const URafLadderComponent& Ladder) const;

	/** Switches to Mode and carries on with the rest of the move in it, without the climbing input */
	void ContinueIn(EMovementMode Mode, float DeltaTime, int32 Iterations);

	/** Bases the character on the first primitive Component (its ladder or seat) is attached under, or on its vehicle's hull, so it moves with it */
	void UpdateBaseTo(const USceneComponent& Component);

	/** Moves a seated character to its seat and holds it there */
	void PhysSeated(const URafVehicleSeatComponent& InSeat, float DeltaTime);

	/** Remembers the character's own stay-based-in-air settings, which apply while it rides nothing */
	void CaptureOwnSettings();

	/** Draws the character's riding state for raf.Vehicles.Debug */
	void DrawRidingDebug() const;

	/** The ladder the player asked to get on, which the next move gets on. On the server, from the client's move. */
	TWeakObjectPtr<URafLadderComponent> ClimbRequest;

	/** The ladder the character climbs, on the server and the owning client. Simulated proxies have none. */
	TWeakObjectPtr<URafLadderComponent> ClimbingLadder;

	/** The seat the character is in, on the server and the owning client. Simulated proxies have none. */
	TWeakObjectPtr<URafVehicleSeatComponent> Seat;

	/** The seat the character was told to leave, until the move that stands up at its exit */
	TWeakObjectPtr<URafVehicleSeatComponent> SeatToLeave;

	/** Moves sent to the server, with the ladder requests in them */
	FRafCharacterNetworkMoveDataContainer RafMoveDataContainer;

	/** The server's answers, with the ladder in corrections */
	FRafCharacterMoveResponseDataContainer RafMoveResponseDataContainer;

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
