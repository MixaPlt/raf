#include "RafCharacterMovementComponent.h"
#include "RafVehicle.h"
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
	const FString Label = FString::Printf(TEXT("%s: %s, base %s%s"), GetRoleName(Character->GetLocalRole()), *Riding, *GetNameSafe(GetMovementBaseObject()), *StaysBased);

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
