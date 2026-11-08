#include "RafVehicle.h"
#include "RafSaveComponent.h"
#include "RafVehiclePartsComponent.h"
#include "RafVehiclePassengerComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "PhysicsEngine/BodySetup.h"
#include "Templates/Function.h"
#include "Raf.h"

const FName ARafVehicle::HullComponentName(TEXT("Hull"));
const FName ARafVehicle::HullCollisionProfile(TEXT("VehicleHull"));
const FName ARafVehicle::PassengerCollisionProfile(TEXT("VehiclePassenger"));
const FName ARafVehicle::BoardingCollisionProfile(TEXT("VehicleBoarding"));

namespace RafVehiclePrivate
{
	/** Returns the passenger component when OtherComp is the capsule of a character that can board vehicles */
	URafVehiclePassengerComponent* FindPassenger(const AActor* OtherActor, const UPrimitiveComponent* OtherComp)
	{
		const ACharacter* Character = Cast<ACharacter>(OtherActor);
		if (!Character || OtherComp != Character->GetCapsuleComponent())
		{
			return nullptr;
		}

		return Character->FindComponentByClass<URafVehiclePassengerComponent>();
	}

	/** Calls Func for every boardable character currently inside the volume */
	void ForEachPassengerInVolume(const UBoxComponent& Volume, TFunctionRef<void(URafVehiclePassengerComponent&)> Func)
	{
		TArray<UPrimitiveComponent*> OverlappingComponents;
		Volume.GetOverlappingComponents(OverlappingComponents);

		for (const UPrimitiveComponent* OtherComp : OverlappingComponents)
		{
			if (URafVehiclePassengerComponent* Passenger = FindPassenger(OtherComp->GetOwner(), OtherComp))
			{
				Func(*Passenger);
			}
		}
	}
}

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
	Hull->SetGenerateOverlapEvents(false);
	Hull->SetCanEverAffectNavigation(false);
	SetRootComponent(Hull);

	// create the boarding volume. It reaches above the hull so passengers stay bound while jumping on top of it
	BoardingVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("BoardingVolume"));
	BoardingVolume->SetupAttachment(Hull);
	BoardingVolume->InitBoxExtent(FVector(500.0f, 300.0f, 350.0f));
	BoardingVolume->SetRelativeLocation(FVector(0.0f, 0.0f, 100.0f));
	BoardingVolume->SetCollisionProfileName(BoardingCollisionProfile);
	BoardingVolume->SetGenerateOverlapEvents(true);
	BoardingVolume->SetCanEverAffectNavigation(false);
	BoardingVolume->ShapeColor = FColor(0, 200, 255);

	BoardingVolume->OnComponentBeginOverlap.AddDynamic(this, &ARafVehicle::OnBoardingVolumeBeginOverlap);
	BoardingVolume->OnComponentEndOverlap.AddDynamic(this, &ARafVehicle::OnBoardingVolumeEndOverlap);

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

void ARafVehicle::BeginPlay()
{
	Super::BeginPlay();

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

	// board characters that were already inside before the vehicle started playing
	RafVehiclePrivate::ForEachPassengerInVolume(*BoardingVolume, [this](URafVehiclePassengerComponent& Passenger)
	{
		Passenger.EnterVehicle(this);
	});
}

void ARafVehicle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// release passengers if the vehicle goes away while the world keeps running
	if (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld)
	{
		RafVehiclePrivate::ForEachPassengerInVolume(*BoardingVolume, [this](URafVehiclePassengerComponent& Passenger)
		{
			Passenger.ExitVehicle(this);
		});
	}

	Super::EndPlay(EndPlayReason);
}

void ARafVehicle::OnBoardingVolumeBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (URafVehiclePassengerComponent* Passenger = RafVehiclePrivate::FindPassenger(OtherActor, OtherComp))
	{
		Passenger->EnterVehicle(this);
	}
}

void ARafVehicle::OnBoardingVolumeEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (URafVehiclePassengerComponent* Passenger = RafVehiclePrivate::FindPassenger(OtherActor, OtherComp))
	{
		Passenger->ExitVehicle(this);
	}
}
