#include "RafVehicle.h"
#include "RafSaveComponent.h"
#include "RafVehiclePartsComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interfaces/MovementBaseInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "Raf.h"

const FName ARafVehicle::HullComponentName(TEXT("Hull"));
const FName ARafVehicle::HullCollisionProfile(TEXT("VehicleHull"));
const FName ARafVehicle::PassengerCollisionProfile(TEXT("VehiclePassenger"));

ARafVehicle::ARafVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;

	// replicate the hull's physics state. Predictive interpolation steers clients' hulls towards it with velocity
	// instead of snapping them, and every machine applies the vehicle's own forces, so there's little to correct
	bReplicates = true;
	SetReplicatingMovement(true);
	SetPhysicsReplicationMode(EPhysicsReplicationMode::PredictiveInterpolation);

	// the defaults are too coarse for big, slow bodies: byte rotations step by 1.4 degrees, about 12 cm at 5 m from
	// the center, and whole degrees per second are a large share of a slow turn
	FRepMovement& RepMovement = GetReplicatedMovement_Mutable();
	RepMovement.LocationQuantizationLevel = EVectorQuantization::RoundOneDecimal;
	RepMovement.VelocityQuantizationLevel = EVectorQuantization::RoundOneDecimal;
	RepMovement.RotationQuantizationLevel = ERotatorQuantization::ShortComponents;

	// create the simulated hull. It's a static mesh by default, so the simple collision of any mesh can be the hull shape.
	// C++ subclasses can swap its class with SetDefaultSubobjectClass(HullComponentName)
	Hull = CreateDefaultSubobject<UPrimitiveComponent, UStaticMeshComponent>(HullComponentName);
	Hull->SetCollisionProfileName(HullCollisionProfile);
	Hull->SetSimulatePhysics(true);
	// at the default threshold a slowly turning hull falls asleep and loses its velocity, so self-righting only creeps
	Hull->BodyInstance.SleepFamily = ESleepFamily::Sensitive;
	Hull->SetGenerateOverlapEvents(false);
	Hull->SetCanEverAffectNavigation(false);
	SetRootComponent(Hull);

	// finds the vehicle's parts (engines, thrusters), updates them on the server and applies their forces on every machine
	Parts = CreateDefaultSubobject<URafVehiclePartsComponent>(TEXT("Parts"));

	// the world save keeps the hull's place and velocities, and the SaveGame state of the vehicle and its attachments
	Save = CreateDefaultSubobject<URafSaveComponent>(TEXT("Save"));
}

void ARafVehicle::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// the vehicle moves, so none of its components may be baked into the navmesh
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetCanEverAffectNavigation(false);
	}
}

ARafVehicle* ARafVehicle::FindVehicleOf(const USceneComponent* Component)
{
	// the hull is the vehicle's root, so the actor at the root of the attachment chain is the vehicle. The chain runs
	// through Child Actor mounts, so attachment meshes count too
	return Component ? Cast<ARafVehicle>(Component->GetAttachmentRootActor()) : nullptr;
}

ARafVehicle* ARafVehicle::FindVehicleRiddenBy(const ACharacter* Character)
{
	// a loop of bases a client briefly holds runs into the limit and counts as riding nothing
	for (int32 Depth = 0; Character && Depth <= MaxCrewmateStack; ++Depth)
	{
		const USceneComponent* const BaseComponent = Cast<USceneComponent>(Character->GetMovementBaseObject());
		if (ARafVehicle* const Vehicle = FindVehicleOf(BaseComponent))
		{
			return Vehicle;
		}

		// a crewmate's capsule moves with whatever the crewmate stands on
		const ACharacter* const Crewmate = BaseComponent ? Cast<ACharacter>(BaseComponent->GetOwner()) : nullptr;
		Character = (Crewmate != Character) ? Crewmate : nullptr;
	}

	return nullptr;
}

void ARafVehicle::BeginPlay()
{
	Super::BeginPlay();

	// each frame the hull moves, the engine updates the overlaps of every component under it, one scene query per
	// collision shape. Nothing aboard uses overlap events, and with none left the engine skips the whole update
	TInlineComponentArray<UPrimitiveComponent*> OverlapPrimitives(this);
	for (UPrimitiveComponent* const Primitive : OverlapPrimitives)
	{
		Primitive->SetGenerateOverlapEvents(false);
	}

	// the hull simulates with its simple collision only. With none, or with complex collision used as simple, it can't simulate
	const UBodySetup* HullBodySetup = Hull->GetBodySetup();
	const bool bHullHasSimpleCollision = HullBodySetup
		&& HullBodySetup->AggGeom.GetElementCount() > 0
		&& HullBodySetup->GetCollisionTraceFlag() != ECollisionTraceFlag::CTF_UseComplexAsSimple;

	if (Hull->BodyInstance.bSimulatePhysics && !bHullHasSimpleCollision)
	{
		UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': the hull has no simple collision (no mesh, no simple shapes, or the mesh uses complex collision as simple), so it can't simulate physics. Give it a mesh with boxes, spheres, capsules or convex hulls as simple collision."),
			*GetName());
	}

	// physics collision on anything but the hull is welded into the hull body,
	// so characters touching it would push the vehicle around
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		const bool bHasPhysicsCollision = CollisionEnabledHasPhysics(Primitive->GetCollisionEnabled());
		const bool bIsHullShape = Primitive == Hull || Primitive->GetCollisionProfileName() == HullCollisionProfile;

		if (bHasPhysicsCollision && !bIsHullShape && !Primitive->IsSimulatingPhysics())
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': component '%s' has physics collision, so it is welded into the hull and characters will push the vehicle. Use the %s preset for collision that characters walk on, or NoCollision."),
				*GetName(), *Primitive->GetName(), *PassengerCollisionProfile.ToString());
		}

		// welding only walks up through primitives, so a scene component or a passenger mesh between a hull shape
		// and the hull leaves the shape as a separate body. Only checked once both bodies exist
		const bool bCanCheckWeld = Hull->BodyInstance.bSimulatePhysics && Hull->IsPhysicsStateCreated() && Primitive->IsPhysicsStateCreated();
		const bool bIsUnweldedHullShape = bIsHullShape && Primitive != Hull && bHasPhysicsCollision && Primitive->GetBodyInstance() != Hull->GetBodyInstance();

		if (bCanCheckWeld && bIsUnweldedHullShape)
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': hull shape '%s' isn't welded into the hull, so it adds no shape or mass to the vehicle. Every component between it and the hull must be another hull shape or a primitive with no collision; a scene component or a passenger mesh in between stops the weld. The shape also mustn't simulate physics itself."),
				*GetName(), *Primitive->GetName());
		}
	}

	// a level streaming out unregisters its components before EndPlay, so riders have to go before that
	LevelRemovedHandle = FWorldDelegates::PreLevelRemovedFromWorld.AddUObject(this, &ARafVehicle::OnPreLevelRemovedFromWorld);
}

void ARafVehicle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FWorldDelegates::PreLevelRemovedFromWorld.Remove(LevelRemovedHandle);
	LevelRemovedHandle.Reset();

	// only while the world keeps running: on teardown riders stay based, so the closing save still keeps them relative to
	// the vehicle. A destroyed vehicle's EndPlay runs before its hull is unregistered, so riders still get its velocity.
	// A streamed-out level's riders were let go already, as removal began, and couldn't land back on it since
	if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		ReleaseRiders();
	}

	Super::EndPlay(EndPlayReason);
}

void ARafVehicle::OnPreLevelRemovedFromWorld(ULevel* RemovedLevel, UWorld* RemovedFromWorld)
{
	// the world's persistent level never streams out, and teardown broadcasts a null level, so teardown doesn't come here
	if (!RemovedLevel || RemovedLevel != GetLevel() || RemovedFromWorld != GetWorld())
	{
		return;
	}

	ReleaseRiders();

	// unregistering the level's components can take several frames. Without collision, a released rider can't land back
	// on a deck that will have no velocity left to hand over by EndPlay. Collision doesn't replicate: each machine streams
	// its own levels
	SetActorEnableCollision(false);

	TArray<AActor*> AttachedActors;
	GetAttachedActors(AttachedActors, true, true);
	for (AActor* const Attached : AttachedActors)
	{
		Attached->SetActorEnableCollision(false);
	}
}

void ARafVehicle::ReleaseRiders()
{
	UWorld* const World = GetWorld();
	if (!World)
	{
		return;
	}

	// once the hull is gone, nothing in the engine clears a base that names it: riders would keep riding settings and
	// lose the vehicle's momentum, and the server would keep telling clients about a base they can't find. Characters
	// standing on a rider follow on their next tick, when the rider's own base is gone
	TArray<ACharacter*, TInlineAllocator<8>> Riders;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		if (FindVehicleOf(Cast<USceneComponent>(It->GetMovementBaseObject())) == this)
		{
			Riders.Add(*It);
		}
	}

	for (ACharacter* const Rider : Riders)
	{
		UCharacterMovementComponent* const Movement = Rider->GetCharacterMovement();
		if (!Movement)
		{
			continue;
		}

		// a walking rider falls first, still based, so ground friction can't eat the vehicle's momentum before the next move
		if (Movement->IsMovingOnGround())
		{
			Movement->SetMovementMode(MOVE_Falling);
		}

		Movement->ApplyImpartedMovementBaseVelocity();

		FMovementBaseInterfaceData NoBase;
		Movement->SetBase(&NoBase);

		UE_LOG(LogRaf, Log, TEXT("%s %s let go of %s as it went away"), RafMachineTag(World), *GetName(), *Rider->GetName());
	}
}
