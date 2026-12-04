#include "RafCharacterMovementComponent.h"
#include "Raf.h"
#include "RafInteractionLibrary.h"
#include "RafInteractorComponent.h"
#include "RafLadderComponent.h"
#include "RafVehicle.h"
#include "RafVehicleSeatComponent.h"
#include "RafWaterSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/MovementBaseInterface.h"
#include "Templates/UnrealTemplate.h"

namespace RafCharacterMovementPrivate
{
	TAutoConsoleVariable<bool> CVarDebugVehicles(
		TEXT("raf.Vehicles.Debug"),
		false,
		TEXT("Draws, from this machine's state, which vehicle each character rides, its movement base and how far it stays based in the air, the velocity the vehicle would hand a rider who leaves, and each ridden hull's center of mass."));

	/** How far from its ladder a climber counts as on it, and climbs instead of moving onto it */
	constexpr float OnLadderTolerance = 2.0f;

	/** How close to an end of the ladder counts as there */
	constexpr float LadderEndTolerance = 1.0f;

	/** How close to the landing's spot counts as arrived, for a climber getting off at the top */
	constexpr float ClimbOffArriveTolerance = 0.5f;

	/** Returns the character's net role as a word, so each window's drawing tells authority, owner and proxy apart */
	const TCHAR* GetRoleName(ENetRole Role)
	{
		switch (Role)
		{
		case ROLE_Authority: return TEXT("authority");
		case ROLE_AutonomousProxy: return TEXT("autonomous");
		case ROLE_SimulatedProxy: return TEXT("simulated");
		default: return TEXT("none");
		}
	}

	/** Reads or writes a ladder in a move or a move's response: one bit when there's none, which is nearly always */
	void SerializeLadder(FArchive& Ar, TWeakObjectPtr<URafLadderComponent>& Ladder)
	{
		bool bHasLadder = Ar.IsSaving() && Ladder.IsValid();
		Ar.SerializeBits(&bHasLadder, 1);

		// the network archive turns the object into a reference the other machine resolves, through the package map
		UObject* Object = bHasLadder && Ar.IsSaving() ? Ladder.Get() : nullptr;
		if (bHasLadder)
		{
			Ar << Object;
		}

		if (Ar.IsLoading())
		{
			Ladder = Cast<URafLadderComponent>(Object);
		}
	}
}

/** A client's saved move, which also remembers the ladder the player asked to get on in it */
class FRafSavedMove : public FSavedMove_Character
{
public:

	/** Ladder the player asked to get on in this move, or null */
	TWeakObjectPtr<URafLadderComponent> ClimbRequest;

	virtual void Clear() override
	{
		FSavedMove_Character::Clear();
		ClimbRequest.Reset();
	}

	virtual void SetMoveFor(ACharacter* Character, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		FSavedMove_Character::SetMoveFor(Character, InDeltaTime, NewAccel, ClientData);

		const URafCharacterMovementComponent* const Movement = Character ? Cast<URafCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
		ClimbRequest = Movement ? Movement->ClimbRequest : nullptr;
	}

	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		// combining keeps only the newer move's data, which would drop a request
		return !ClimbRequest.IsValid() && !static_cast<const FRafSavedMove&>(*NewMove).ClimbRequest.IsValid()
			&& FSavedMove_Character::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}

	virtual bool IsImportantMove(const FSavedMovePtr& LastAckedMove) const override
	{
		// later packets carry the oldest important move the server hasn't acknowledged again, so a lost packet loses a
		// request only while an earlier change is still waiting
		return ClimbRequest.IsValid() || FSavedMove_Character::IsImportantMove(LastAckedMove);
	}
};

/** A client's prediction data, which saves moves as FRafSavedMove */
class FRafNetworkPredictionData_Client : public FNetworkPredictionData_Client_Character
{
public:

	explicit FRafNetworkPredictionData_Client(const UCharacterMovementComponent& ClientMovement)
		: FNetworkPredictionData_Client_Character(ClientMovement)
	{
	}

	virtual FSavedMovePtr AllocateNewMove() override
	{
		return FSavedMovePtr(new FRafSavedMove());
	}
};

void FRafCharacterNetworkMoveData::ClientFillNetworkMoveData(const FSavedMove_Character& ClientMove, ENetworkMoveType MoveType)
{
	FCharacterNetworkMoveData::ClientFillNetworkMoveData(ClientMove, MoveType);

	ClimbRequest = static_cast<const FRafSavedMove&>(ClientMove).ClimbRequest;
}

bool FRafCharacterNetworkMoveData::Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap, ENetworkMoveType MoveType)
{
	FCharacterNetworkMoveData::Serialize(CharacterMovement, Ar, PackageMap, MoveType);

	RafCharacterMovementPrivate::SerializeLadder(Ar, ClimbRequest);
	return !Ar.IsError();
}

FRafCharacterNetworkMoveDataContainer::FRafCharacterNetworkMoveDataContainer()
{
	NewMoveData = &RafMoveData[0];
	PendingMoveData = &RafMoveData[1];
	OldMoveData = &RafMoveData[2];
}

void FRafCharacterMoveResponseDataContainer::ServerFillResponseData(const UCharacterMovementComponent& CharacterMovement, const FClientAdjustment& PendingAdjustment)
{
	FCharacterMoveResponseDataContainer::ServerFillResponseData(CharacterMovement, PendingAdjustment);

	ClimbingLadder = static_cast<const URafCharacterMovementComponent&>(CharacterMovement).GetClimbingLadder();
}

bool FRafCharacterMoveResponseDataContainer::Serialize(UCharacterMovementComponent& CharacterMovement, FArchive& Ar, UPackageMap* PackageMap)
{
	if (!FCharacterMoveResponseDataContainer::Serialize(CharacterMovement, Ar, PackageMap))
	{
		return false;
	}

	// only corrections set the client's state
	if (IsCorrection())
	{
		RafCharacterMovementPrivate::SerializeLadder(Ar, ClimbingLadder);
	}
	return !Ar.IsError();
}

URafCharacterMovementComponent::URafCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetNetworkMoveDataContainer(RafMoveDataContainer);
	SetMoveResponseDataContainer(RafMoveResponseDataContainer);
}

bool URafCharacterMovementComponent::IsClimbing() const
{
	const ERafCustomMovementMode Mode = GetRafCustomMovementMode();
	return Mode == ERafCustomMovementMode::ClimbingOn || Mode == ERafCustomMovementMode::Climbing || Mode == ERafCustomMovementMode::ClimbingOff;
}

ERafCustomMovementMode URafCharacterMovementComponent::GetRafCustomMovementMode() const
{
	return MovementMode == MOVE_Custom ? static_cast<ERafCustomMovementMode>(CustomMovementMode) : ERafCustomMovementMode::None;
}

URafLadderComponent* URafCharacterMovementComponent::GetClimbingLadder() const
{
	return IsClimbing() ? ClimbingLadder.Get() : nullptr;
}

bool URafCharacterMovementComponent::IsSeated() const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == static_cast<uint8>(ERafCustomMovementMode::Seated);
}

void URafCharacterMovementComponent::SetSeat(URafVehicleSeatComponent* NewSeat)
{
	SeatToLeave = NewSeat ? nullptr : Seat;
	Seat = NewSeat;
}

bool URafCharacterMovementComponent::CanStartClimbing() const
{
	return IsMovingOnGround() || IsFalling() || IsSwimming();
}

void URafCharacterMovementComponent::RequestClimb(URafLadderComponent* Ladder)
{
	ClimbRequest = Ladder;
}

bool URafCharacterMovementComponent::CanGetOn(URafLadderComponent& Ladder) const
{
	if (!CharacterOwner || !Ladder.IsInteractionEnabled() || !CanStartClimbing())
	{
		return false;
	}

	// the reach an interaction gets on the server, and the ladder's own limit with the same slack, so a client that got
	// on a ladder it saw within reach gets on in the server's copy of the move too
	const URafInteractorComponent* const Interactor = CharacterOwner->FindComponentByClass<URafInteractorComponent>();
	if (!Interactor)
	{
		return false;
	}

	const float Tolerance = Interactor->ServerDistanceTolerance;
	const double Distance = URafInteractionLibrary::GetDistanceToInteractable(&Ladder, CharacterOwner->GetPawnViewLocation());
	return Distance <= Interactor->InteractionDistance + Tolerance && Ladder.IsNearEnough(*CharacterOwner, Tolerance);
}

FNetworkPredictionData_Client* URafCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		URafCharacterMovementComponent* const MutableThis = const_cast<URafCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData = new FRafNetworkPredictionData_Client(*this);
	}
	return ClientPredictionData;
}

void URafCharacterMovementComponent::MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel)
{
	// the ladder asked for in this move: on the server from the client's move, in a client's replay from its saved move
	if (const FCharacterNetworkMoveData* const MoveData = GetCurrentNetworkMoveData())
	{
		ClimbRequest = static_cast<const FRafCharacterNetworkMoveData*>(MoveData)->ClimbRequest;
	}

	Super::MoveAutonomous(ClientTimeStamp, DeltaTime, CompressedFlags, NewAccel);
}

bool URafCharacterMovementComponent::ClientUpdatePositionAfterServerUpdate()
{
	// the replay sets and clears ClimbRequest move by move. A press still waiting for this frame's move must survive it,
	// as the engine keeps the jump press
	const TWeakObjectPtr<URafLadderComponent> PendingRequest = ClimbRequest;
	const bool bResult = Super::ClientUpdatePositionAfterServerUpdate();
	ClimbRequest = PendingRequest;
	return bResult;
}

void URafCharacterMovementComponent::OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float TimeStamp, FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, FVector ServerGravityDirection)
{
	Super::OnClientCorrectionReceived(ClientData, TimeStamp, NewLocation, NewVelocity, NewMovementBaseInterfaceData, NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode, ServerGravityDirection);

	// a correction names the ladder the server's copy climbs. Here, once the engine has accepted the correction and before
	// it applies the corrected mode and replays the moves since, which climb that ladder
	ClimbingLadder = static_cast<const FRafCharacterMoveResponseDataContainer&>(GetMoveResponseDataContainer()).ClimbingLadder;
}

void URafCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	if (!IsClimbing())
	{
		ClimbingLadder.Reset();
	}
	if (!IsClimbing() && !IsSeated())
	{
		return;
	}

	// entering a custom mode cleared the base. A climber moves with what its ladder is attached to, and a seated
	// character with what its seat is. Simulated proxies have no ladder or seat: they take the base the server sent,
	// which replication sends again only when it changes
	const URafLadderComponent* const Ladder = ClimbingLadder.Get();
	const URafVehicleSeatComponent* const CurrentSeat = IsSeated() ? Seat.Get() : nullptr;
	if (Ladder)
	{
		UpdateBaseTo(*Ladder);
	}
	else if (CurrentSeat)
	{
		UpdateBaseTo(*CurrentSeat);
	}
	else if (CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		const FBasedMovementInfo& ReplicatedBase = CharacterOwner->GetReplicatedBasedMovement();
		FMovementBaseInterfaceData BaseData = MovementBaseUtility::GetMovementBaseDataFromPhysicsOwner(ReplicatedBase.MovementBaseInterfaceData.PhysicsObjectOwner.Get());
		if (BaseData.IsValid())
		{
			SetBase(&BaseData, ReplicatedBase.BoneName);
		}
	}
}

void URafCharacterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (IsSeated() && CharacterOwner)
	{
		// simulated proxies stay where replication puts them, relative to the base
		if (CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy || DeltaTime < MIN_TICK_TIME)
		{
			return;
		}

		// the seat can go with its vehicle: fall, with whatever velocity the vehicle handed over
		if (const URafVehicleSeatComponent* const CurrentSeat = Seat.Get())
		{
			PhysSeated(*CurrentSeat, DeltaTime);
		}
		else
		{
			ContinueIn(MOVE_Falling, DeltaTime, Iterations);
		}
		return;
	}

	if (!IsClimbing() || !CharacterOwner)
	{
		Super::PhysCustom(DeltaTime, Iterations);
		return;
	}

	// simulated proxies have no ladder and no input. They carry on with the replicated velocity between updates, as the
	// engine's modes do
	if (CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		const FVector Delta = Velocity * DeltaTime;
		FHitResult Hit;
		SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
		if (Hit.IsValidBlockingHit())
		{
			SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
		}
		return;
	}

	if (DeltaTime < MIN_TICK_TIME)
	{
		return;
	}

	// the ladder can go with its vehicle: fall, with whatever velocity the vehicle handed over
	const URafLadderComponent* const Ladder = ClimbingLadder.Get();
	if (!Ladder)
	{
		ContinueIn(MOVE_Falling, DeltaTime, Iterations);
		return;
	}

	UpdateBaseTo(*Ladder);

	if (CustomMovementMode == static_cast<uint8>(ERafCustomMovementMode::ClimbingOff))
	{
		PhysClimbingOff(*Ladder, DeltaTime);
	}
	else
	{
		PhysClimbing(*Ladder, DeltaTime, Iterations);
	}
}

void URafCharacterMovementComponent::PhysClimbing(const URafLadderComponent& Ladder, float DeltaTime, int32 Iterations)
{
	using namespace RafCharacterMovementPrivate;

	// where the feet are along the ladder, and whether the character is on it yet or still moving onto it
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Up = Ladder.GetUpVector();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector FromFoot = Location - Ladder.GetClimbLocation(0.0f, HalfHeight, Radius);
	const float FeetHeight = FVector::DotProduct(FromFoot, Up);
	const bool bOnLadder = (FromFoot - Up * FMath::Clamp(FeetHeight, 0.0f, Ladder.Height)).SizeSquared() <= FMath::Square(OnLadderTolerance);
	const float Input = GetClimbInput();

	// a character getting on climbs only once it's on the ladder (the user's call)
	if (bOnLadder && CustomMovementMode == static_cast<uint8>(ERafCustomMovementMode::ClimbingOn))
	{
		SetMovementMode(MOVE_Custom, static_cast<uint8>(ERafCustomMovementMode::Climbing));
	}

	// up past the top gets off onto the landing, and down at the foot onto the floor
	if (bOnLadder && Input > 0.0f && FeetHeight >= Ladder.Height - LadderEndTolerance && CanClimbOffTop(Ladder))
	{
		SetMovementMode(MOVE_Custom, static_cast<uint8>(ERafCustomMovementMode::ClimbingOff));
		StartNewPhysics(DeltaTime, Iterations + 1);
		return;
	}
	if (bOnLadder && Input < 0.0f && FeetHeight <= LadderEndTolerance)
	{
		Velocity = FVector::ZeroVector;
		ContinueIn(MOVE_Walking, DeltaTime, Iterations);
		return;
	}

	// climbing waits until the character is on the ladder: one who got on from the landing at the top would otherwise
	// climb down into it
	const float TargetHeight = FMath::Clamp(FeetHeight + (bOnLadder ? Input * ClimbSpeed * DeltaTime : 0.0f), 0.0f, Ladder.Height);
	const FVector ToTarget = Ladder.GetClimbLocation(TargetHeight, HalfHeight, Radius) - Location;
	const FVector Delta = bOnLadder ? ToTarget : ToTarget.GetClampedToMaxSize(ClimbOnSpeed * DeltaTime);

	FHitResult Hit;
	SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
	if (Hit.IsValidBlockingHit())
	{
		// climbing down onto a floor above the foot gets off there
		if (bOnLadder && Input < 0.0f && IsWalkable(Hit))
		{
			Velocity = FVector::ZeroVector;
			ContinueIn(MOVE_Walking, DeltaTime * (1.0f - Hit.Time), Iterations);
			return;
		}

		// something in the way of getting on stops the character there, off the ladder (the user's call)
		if (CustomMovementMode == static_cast<uint8>(ERafCustomMovementMode::ClimbingOn))
		{
			if (CharacterOwner->HasAuthority())
			{
				UE_LOG(LogRaf, Log, TEXT("Climbing: %s can't reach %s, %s is in the way"), *CharacterOwner->GetName(), *Ladder.GetName(), *GetNameSafe(Hit.GetActor()));
			}
			Velocity = FVector::ZeroVector;
			ContinueIn(CanEverSwim() && IsInWater() ? MOVE_Swimming : MOVE_Walking, DeltaTime * (1.0f - Hit.Time), Iterations);
			return;
		}
		SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
	}

	// for animation, and for simulated proxies, which carry on with it between updates
	Velocity = (UpdatedComponent->GetComponentLocation() - Location) / DeltaTime;
}

void URafCharacterMovementComponent::PhysClimbingOff(const URafLadderComponent& Ladder, float DeltaTime)
{
	using namespace RafCharacterMovementPrivate;

	// moves only while the player pushes, so they never lose control (the user's call): forward goes straight up until
	// the feet clear the landing's edge, then across onto it; back returns to the ladder. A glide, never a jump to the
	// spot, worked out from the ladder each move, so it follows a moving vehicle and a replay takes the same path
	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Location = UpdatedComponent->GetComponentLocation();
	const FVector Exit = Ladder.GetTopExitLocation(HalfHeight);
	const FVector Back = Ladder.GetClimbLocation(Ladder.Height, HalfHeight, Radius);
	const float Input = GetClimbInput();
	FVector ToGo = FVector::ZeroVector;
	if (Input > 0.0f)
	{
		const FVector Up = Ladder.GetUpVector();
		const float Rise = FVector::DotProduct(Exit - Location, Up);
		ToGo = Rise > ClimbOffArriveTolerance ? Up * Rise : Exit - Location;
	}
	else if (Input < 0.0f)
	{
		ToGo = Back - Location;
	}
	const FVector Delta = ToGo.GetClampedToMaxSize(FMath::Abs(Input) * ClimbOffSpeed * DeltaTime);

	if (!Delta.IsNearlyZero())
	{
		FHitResult Hit;
		SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);
		if (Hit.IsValidBlockingHit())
		{
			SlideAlongSurface(Delta, 1.0f - Hit.Time, Hit.Normal, Hit, true);
		}
	}

	const FVector NewLocation = UpdatedComponent->GetComponentLocation();
	Velocity = (NewLocation - Location) / DeltaTime;

	// on the landing: walk from here. Back on the ladder: climb it
	if (Input > 0.0f && FVector::DistSquared(NewLocation, Exit) <= FMath::Square(ClimbOffArriveTolerance))
	{
		Velocity = FVector::ZeroVector;
		SetMovementMode(MOVE_Walking);
	}
	else if (Input < 0.0f && FVector::DistSquared(NewLocation, Back) <= FMath::Square(ClimbOffArriveTolerance))
	{
		Velocity = FVector::ZeroVector;
		SetMovementMode(MOVE_Custom, static_cast<uint8>(ERafCustomMovementMode::Climbing));
	}
}

float URafCharacterMovementComponent::GetClimbInput() const
{
	const float MaxAccel = GetMaxAcceleration();
	return MaxAccel > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Acceleration, -GetGravityDirection()) / MaxAccel, -1.0f, 1.0f) : 0.0f;
}

bool URafCharacterMovementComponent::CanClimbOffTop(const URafLadderComponent& Ladder) const
{
	const FVector Exit = Ladder.GetTopExitLocation(CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return !OverlapTest(Exit, UpdatedComponent->GetComponentQuat(), UpdatedComponent->GetCollisionObjectType(), GetPawnCapsuleCollisionShape(SHRINK_None), CharacterOwner);
}

void URafCharacterMovementComponent::ContinueIn(EMovementMode Mode, float DeltaTime, int32 Iterations)
{
	// the climbing input means nothing off the ladder, and on a moving base the server's copy of it leans a little
	// sideways, since the hull's turn differs between machines: kept, it would make the rest of the move differ
	Acceleration = FVector::ZeroVector;
	SetMovementMode(Mode);
	StartNewPhysics(DeltaTime, Iterations + 1);
}

void URafCharacterMovementComponent::UpdateBaseTo(const USceneComponent& Component)
{
	// the first primitive the component is attached under
	UPrimitiveComponent* Base = nullptr;
	for (USceneComponent* Parent = Component.GetAttachParent(); Parent && !Base; Parent = Parent->GetAttachParent())
	{
		Base = Cast<UPrimitiveComponent>(Parent);
	}

	// SetBase swaps a vehicle's part for its hull, so compare with what it would set, or this sets it every move
	const ARafVehicle* const Vehicle = ARafVehicle::FindVehicleOf(Base);
	const UObject* const ExpectedBase = Vehicle && Vehicle->GetHull() ? Vehicle->GetHull() : Base;

	if (GetMovementBaseObject() != ExpectedBase)
	{
		FMovementBaseInterfaceData BaseData = Base ? FMovementBaseInterfaceData(Base) : FMovementBaseInterfaceData();
		SetBase(&BaseData);
	}
}

void URafCharacterMovementComponent::PhysSeated(const URafVehicleSeatComponent& InSeat, float DeltaTime)
{
	UpdateBaseTo(InSeat);

	// worked out from the seat each move, so it follows a moving vehicle. No sweep: the way to the seat can pass through
	// the helm or the chair
	const FVector Target = InSeat.GetSeatLocation(CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Delta = (Target - UpdatedComponent->GetComponentLocation()).GetClampedToMaxSize(SeatMoveSpeed * DeltaTime);
	MoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), false);

	// at rest relative to the base, for animation and simulated proxies
	Velocity = FVector::ZeroVector;
}

ARafVehicle* URafCharacterMovementComponent::GetRidingVehicle() const
{
	return RidingVehicle.Get();
}

void URafCharacterMovementComponent::UpdateRiding()
{
	CaptureOwnSettings();

	ARafVehicle* const Vehicle = ARafVehicle::FindVehicleRiddenBy(CharacterOwner);
	RidingVehicle = Vehicle;
	bRiding = Vehicle != nullptr;

	// the engine reads these at its next decision: a rider who starts falling keeps the base, and the airborne check lets
	// them go, with the vehicle's velocity, once no floor of the vehicle is within the height below them
	bStayBasedInAir = bOwnStayBasedInAir || bRiding;
	StayBasedInAirHeight = Vehicle ? Vehicle->GetPassengerStayBasedInAirHeight() : OwnStayBasedInAirHeight;
}

void URafCharacterMovementComponent::InitializeComponent()
{
	Super::InitializeComponent();

	// Blueprint and instance values are in place by now, and the first base comes later, at possession
	CaptureOwnSettings();
}

void URafCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// some changes never reach BaseChange: a crewmate under the character leaving its vehicle, which moves also catch in
	// UpdateBasedMovement, or a base that died without letting its riders go, which nothing else catches. Simulated
	// proxies rely on this alone
	const ARafVehicle* const Vehicle = ARafVehicle::FindVehicleRiddenBy(CharacterOwner);
	if (Vehicle != RidingVehicle.Get() || bRiding != (Vehicle != nullptr))
	{
		UpdateRiding();
	}

#if ENABLE_DRAW_DEBUG
	if (RafCharacterMovementPrivate::CVarDebugVehicles.GetValueOnGameThread())
	{
		DrawRidingDebug();
	}
#endif
}

void URafCharacterMovementComponent::SetBase(FMovementBaseInterfaceData* MovementBaseInterfaceData, const FName BoneName, bool bNotifyActor)
{
	// a vehicle's decks and mounted attachments are query-only collision carried by one simulated hull. Basing on the hull
	// hands a rider who leaves mid-air its linear and angular velocity, which the decks don't have. Built in a copy: the
	// caller's data can be the character's own current base
	FMovementBaseInterfaceData HullData;
	if (MovementBaseInterfaceData && MovementBaseInterfaceData->IsValid() && BoneName.IsNone())
	{
		const USceneComponent* const BaseComponent = Cast<USceneComponent>(MovementBaseInterfaceData->GetMovementBaseObject());
		const ARafVehicle* const Vehicle = ARafVehicle::FindVehicleOf(BaseComponent);
		UPrimitiveComponent* const Hull = Vehicle ? Vehicle->GetHull() : nullptr;

		if (Hull && Hull != BaseComponent)
		{
			HullData = FMovementBaseInterfaceData(Hull);
			MovementBaseInterfaceData = &HullData;
		}
	}

	Super::SetBase(MovementBaseInterfaceData, BoneName, bNotifyActor);
}

FVector URafCharacterMovementComponent::GetImpartedMovementBaseVelocity() const
{
	const FVector Imparted = Super::GetImpartedMovementBaseVelocity();

	// a crewmate's capsule moves with whatever the crewmate stands on, but its velocity is the crewmate's own, relative to
	// that. Adding each crewmate's base velocity down the chain keeps the vehicle's momentum when this character leaves.
	// Only a chain that ends on something other than a character counts. A loop, which a client can briefly hold, or a
	// stack taller than the limit hands over the first link alone, as the engine would: FindVehicleRiddenBy counts both
	// as riding nothing
	FVector ChainImparted = FVector::ZeroVector;
	TArray<const ACharacter*, TInlineAllocator<ARafVehicle::MaxCrewmateStack + 1>> Visited;
	Visited.Add(CharacterOwner);

	const ACharacter* Rider = CharacterOwner;
	for (int32 NumCrewmates = 0; Rider; ++NumCrewmates)
	{
		const USceneComponent* const BaseComponent = Cast<USceneComponent>(Rider->GetMovementBaseObject());
		const ACharacter* const Crewmate = BaseComponent ? Cast<ACharacter>(BaseComponent->GetOwner()) : nullptr;
		if (!Crewmate)
		{
			return Imparted + ChainImparted;
		}

		if (NumCrewmates >= ARafVehicle::MaxCrewmateStack || Visited.Contains(Crewmate))
		{
			return Imparted;
		}

		Visited.Add(Crewmate);

		// the engine's own version for each link, so this walk is the only one
		if (const UCharacterMovementComponent* const CrewmateMovement = Crewmate->GetCharacterMovement())
		{
			ChainImparted += CrewmateMovement->UCharacterMovementComponent::GetImpartedMovementBaseVelocity();
		}

		Rider = Crewmate;
	}

	return Imparted;
}

void URafCharacterMovementComponent::UpdateBasedMovement(float DeltaSeconds)
{
	// riding can end without the base changing: a crewmate under the character stops riding. Notice it inside the move, so
	// the server and the owning client agree, and let a falling character go as the engine would have if it hadn't been
	// riding when it started falling. Simulated proxies take their base from replication
	if (CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		const ARafVehicle* const Vehicle = ARafVehicle::FindVehicleRiddenBy(CharacterOwner);
		if (Vehicle != RidingVehicle.Get() || bRiding != (Vehicle != nullptr))
		{
			UpdateRiding();
		}

		const FMovementBaseInterfaceData* const BaseData = GetMovementBaseInterfaceData();
		if (IsFalling() && !bStayBasedInAir && BaseData && BaseData->IsValid())
		{
			ApplyImpartedMovementBaseVelocity();

			FMovementBaseInterfaceData NoBase;
			SetBase(&NoBase);
			return;
		}
	}

	Super::UpdateBasedMovement(DeltaSeconds);
}

void URafCharacterMovementComponent::OnTeleported()
{
	// a teleport ends with a landing where the character was put, and it keeps the velocity it had there
	TGuardValue<bool> TeleportGuard(bTeleporting, true);
	Super::OnTeleported();
}

void URafCharacterMovementComponent::SetPostLandedPhysics(const FHitResult& Hit)
{
	// velocity on a moving base is relative to it, and landing can change the base. Read the old frame before Super
	// replaces the base, so velocity can be carried into the new frame below
	const ARafVehicle* const VehicleBefore = ARafVehicle::FindVehicleRiddenBy(CharacterOwner);
	const FVector ImpartedBefore = GetImpartedMovementBaseVelocity();

	Super::SetPostLandedPhysics(Hit);

	// only landings that involve a vehicle: other bases keep the engine's behaviour. Runs alike in the server's moves, the
	// owning client's prediction and its replays; corrections set velocity themselves and never land here. A rider landing
	// back on the vehicle it stayed based on changes nothing, since both frames are the same
	const ARafVehicle* const VehicleAfter = ARafVehicle::FindVehicleRiddenBy(CharacterOwner);
	if (!bTeleporting && (VehicleBefore || VehicleAfter) && IsMovingOnGround())
	{
		Velocity += ProjectToGravityFloor(ImpartedBefore - GetImpartedMovementBaseVelocity());
	}
}

bool URafCharacterMovementComponent::IsCenterInWater() const
{
	if (!UpdatedComponent)
	{
		return false;
	}

	// the engine asks for the physics volume many times in a move. The answer only changes with the place or the frame
	const FVector Center = UpdatedComponent->GetComponentLocation();
	if (WaterQueryFrame != GFrameCounter || WaterQueryLocation != Center)
	{
		const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this);
		bWaterQueryResult = Water && Water->IsInWater(Center);
		WaterQueryFrame = GFrameCounter;
		WaterQueryLocation = Center;
	}
	return bWaterQueryResult;
}

APhysicsVolume* URafCharacterMovementComponent::GetPhysicsVolume() const
{
	// physics volumes are level brushes, so a vehicle can't carry one. In water the engine gets one water volume with no
	// shape instead, and its own checks (possession, landing, teleports, leaving the water) follow from it
	if (IsCenterInWater())
	{
		const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this);
		if (APhysicsVolume* const WaterVolume = Water ? Water->GetWaterPhysicsVolume() : nullptr)
		{
			return WaterVolume;
		}
	}
	return Super::GetPhysicsVolume();
}

float URafCharacterMovementComponent::ImmersionDepth() const
{
	// water has no surface yet, so a swimmer is always fully under. A flooded volume's surface will count here
	return IsInWater() ? 1.0f : 0.0f;
}

void URafCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);

	// ladders, inside the move, so the server and the owning client get on and let go in the same one. Simulated proxies
	// take the replicated mode
	if (CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		// seats: the server decides who sits, and the moves follow. Standing up falls, which lands on the floor at once
		const URafVehicleSeatComponent* const CurrentSeat = Seat.Get();
		if (CurrentSeat && !IsSeated())
		{
			Velocity = FVector::ZeroVector;
			Acceleration = FVector::ZeroVector;
			SetMovementMode(MOVE_Custom, static_cast<uint8>(ERafCustomMovementMode::Seated));
		}
		else if (!CurrentSeat && IsSeated())
		{
			// from the seat's exit: the capsule sits inside a chair's collision. No sweep, as on the way in
			if (const URafVehicleSeatComponent* const LeftSeat = SeatToLeave.Get())
			{
				const FVector Exit = LeftSeat->GetExitLocation(CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				MoveUpdatedComponent(Exit - UpdatedComponent->GetComponentLocation(), UpdatedComponent->GetComponentQuat(), false);
			}
			SeatToLeave.Reset();
			SetMovementMode(MOVE_Falling);
		}

		// Jump lets go with a push away from the ladder. Here, because the move clears the press before its physics runs;
		// the velocity before the mode, since falling adds the base's velocity for a character that rides nothing. The
		// climbing input goes, as in ContinueIn
		if (IsClimbing() && CharacterOwner->bPressedJump)
		{
			const URafLadderComponent* const Ladder = ClimbingLadder.Get();
			Velocity = Ladder ? Ladder->GetForwardVector() * ClimbLetGoSpeed : FVector::ZeroVector;
			Acceleration = FVector::ZeroVector;
			SetMovementMode(MOVE_Falling);
		}

		// getting on, in the move after the press. The server takes the ladder from the client's copy of this move
		URafLadderComponent* const Ladder = ClimbRequest.Get();
		ClimbRequest.Reset();
		if (Ladder)
		{
			if (CanGetOn(*Ladder))
			{
				// the ladder before the mode, whose change bases the climber on what the ladder is attached to. Climbing
				// moves set the velocity, so getting on starts from rest
				ClimbingLadder = Ladder;
				Velocity = FVector::ZeroVector;
				SetMovementMode(MOVE_Custom, static_cast<uint8>(ERafCustomMovementMode::ClimbingOn));
			}
			else if (CharacterOwner->HasAuthority())
			{
				UE_LOG(LogRaf, Log, TEXT("Climbing: %s can't get on %s (movement mode %s)"), *CharacterOwner->GetName(), *Ladder->GetName(), *GetMovementName());
			}
		}
	}

	// the engine starts a walking or falling character swimming only when its capsule enters a placed water volume, and
	// Raf's water has no shape. Inside the move, so the server and the owning client switch on the same one. Simulated
	// proxies take the replicated mode
	if (CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy && (IsMovingOnGround() || IsFalling()) && CanEverSwim() && IsInWater())
	{
		SetMovementMode(MOVE_Swimming);

		// a swimmer who lets go stops within about a meter (the user's call), which holds from swimming speed: someone
		// walking or falling in faster would glide on
		Velocity = Velocity.GetClampedToMaxSize(GetMaxSpeed());
	}
}

FRotator URafCharacterMovementComponent::ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const
{
	// a climber faces the ladder, upright
	if (const URafLadderComponent* const Ladder = GetClimbingLadder())
	{
		const FVector Facing = ProjectToGravityFloor(-Ladder->GetForwardVector());
		return Facing.SizeSquared() < UE_KINDA_SMALL_NUMBER ? CurrentRotation : Facing.Rotation();
	}

	// a seated character faces the way its seat does
	if (const URafVehicleSeatComponent* const CurrentSeat = IsSeated() ? Seat.Get() : nullptr)
	{
		const FVector Facing = ProjectToGravityFloor(CurrentSeat->GetForwardVector());
		return Facing.SizeSquared() < UE_KINDA_SMALL_NUMBER ? CurrentRotation : Facing.Rotation();
	}

	// a swimmer stays upright, and acceleration straight up or down has no heading: the engine would turn it to face +X
	if (IsSwimming() && Acceleration.SizeSquared() >= UE_KINDA_SMALL_NUMBER)
	{
		const FVector Level = ProjectToGravityFloor(Acceleration);
		return Level.SizeSquared() < UE_KINDA_SMALL_NUMBER ? CurrentRotation : Level.Rotation();
	}
	return Super::ComputeOrientToMovementRotation(CurrentRotation, DeltaTime, DeltaRotation);
}

void URafCharacterMovementComponent::CaptureOwnSettings()
{
	if (bCapturedOwnSettings)
	{
		return;
	}

	bOwnStayBasedInAir = bStayBasedInAir;
	OwnStayBasedInAirHeight = StayBasedInAirHeight;
	bCapturedOwnSettings = true;
}

void URafCharacterMovementComponent::DrawRidingDebug() const
{
#if ENABLE_DRAW_DEBUG
	using namespace RafCharacterMovementPrivate;

	const ACharacter* const Character = CharacterOwner;
	const UWorld* const World = GetWorld();
	if (!Character || !World)
	{
		return;
	}

	const float HalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Location = Character->GetActorLocation();
	const ARafVehicle* const Vehicle = RidingVehicle.Get();

	const FString Riding = Vehicle ? FString::Printf(TEXT("rides %s"), *Vehicle->GetName()) : FString(TEXT("rides nothing"));
	const FString StaysBased = bStayBasedInAir ? FString::Printf(TEXT(", stays based within %.0f cm"), StayBasedInAirHeight) : FString();
	const FString Seated = IsSeated() ? FString::Printf(TEXT(", seat %s"), *GetNameSafe(Seat.Get())) : FString();
	const FString Label = FString::Printf(TEXT("%s: %s, base %s%s%s"), GetRoleName(Character->GetLocalRole()), *Riding, *GetNameSafe(GetMovementBaseObject()), *StaysBased, *Seated);

	// 0 draws for one frame; a negative duration would never expire
	DrawDebugString(World, Location + FVector(0.0, 0.0, HalfHeight + 40.0), Label, nullptr, Vehicle ? FColor::Green : FColor::Silver, 0.0f, true);

	if (Vehicle)
	{
		// what a rider who leaves now would be handed, drawn as half a second of travel from the feet
		const FVector Feet = Location - FVector(0.0, 0.0, HalfHeight);
		DrawDebugDirectionalArrow(World, Feet, Feet + GetImpartedMovementBaseVelocity() * 0.5, 20.0f, FColor::Cyan, false, -1.0f, 0, 2.0f);

		if (const UPrimitiveComponent* const Hull = Vehicle->GetHull())
		{
			DrawDebugPoint(World, Hull->GetCenterOfMass(), 12.0f, FColor::Yellow, false, -1.0f);
		}
	}
#endif
}
