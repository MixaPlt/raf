#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafVehicle.generated.h"

class ACharacter;
class UPrimitiveComponent;
class URafSaveComponent;
class URafVehiclePartsComponent;
class USceneComponent;

/**
 *  Base class for physics-driven vehicles that characters can ride inside or on top of.
 *
 *  Collision is split in two:
 *  - Hull: the simulated root body (VehicleHull preset). It collides with the world and other
 *    vehicles but ignores characters and gameplay traces. It's a static mesh component by default,
 *    so the hull shape is the simple collision of whatever mesh you assign (boxes, spheres, capsules,
 *    convex hulls). C++ subclasses can swap in another primitive type with
 *    SetDefaultSubobjectClass(HullComponentName). Child primitives that also use the VehicleHull
 *    preset weld into the root body, which lets you extend the hull with extra shapes. Attach them to
 *    the hull, to another hull shape or to a primitive with no collision: welding only walks up
 *    through primitives, so a scene component or a passenger mesh in between stops it.
 *  - Passenger collision: child primitives with the VehiclePassenger preset (query only). This is
 *    what characters walk on and what traces hit. It follows the hull but never affects its
 *    physics, so it can use complex (per-polygon) collision.
 *
 *  Characters ride the vehicle by standing on it, on its own passenger collision or on an attachment mounted on it.
 *  URafCharacterMovementComponent bases them on the hull, so they move and turn with it, and keeps them based while
 *  they jump or fall above it. A vehicle that's destroyed during play lets its riders go with its velocity.
 */
UCLASS(Abstract)
class ARafVehicle : public AActor
{
	GENERATED_BODY()

	/** Simulated physics body of the vehicle. A static mesh component unless a C++ subclass swaps its class; only its simple collision is used. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UPrimitiveComponent> Hull;

	/** Runs the vehicle's parts, such as thrusters, and holds the links from controls to parts */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafVehiclePartsComponent> Parts;

	/** Saves the vehicle with the world: where it is, how it moves, and the state of its parts, attachments and doors */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafSaveComponent> Save;

protected:

	/** How far below an airborne rider to look for a floor of this vehicle before letting them go with the vehicle's velocity */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle|Passengers", meta=(ClampMin="0", Units="cm"))
	float PassengerStayBasedInAirHeight = 1000.f;

public:

	/** Name of the hull component. Pass it to FObjectInitializer::SetDefaultSubobjectClass to change the hull's type in a C++ subclass. */
	static const FName HullComponentName;

	/** Collision preset of the simulated hull */
	static const FName HullCollisionProfile;

	/** Collision preset for everything characters walk on and traces hit */
	static const FName PassengerCollisionProfile;

	/**
	 *  Most crewmates standing on each other that riding follows down to a vehicle. Every walk up a chain of crewmates
	 *  stops here: on a client, two characters' bases can briefly point at each other, because a replicated base is
	 *  copied even when the engine refuses it as a loop.
	 */
	static constexpr int32 MaxCrewmateStack = 8;

	/** Constructor */
	ARafVehicle(const FObjectInitializer& ObjectInitializer);

	/** Keeps the moving vehicle out of the navmesh */
	virtual void OnConstruction(const FTransform& Transform) override;

	/**
	 *  Returns the vehicle a component is part of: the one whose hull is the root of the component's attachment chain,
	 *  through mounted attachments too, or null. Attachment chains cross actors only once they're attached, which on
	 *  clients waits for the attachment to replicate.
	 */
	static ARafVehicle* FindVehicleOf(const USceneComponent* Component);

	/** Returns the vehicle a character rides: the one its movement base is part of, or the one a crewmate it stands on rides, or null */
	static ARafVehicle* FindVehicleRiddenBy(const ACharacter* Character);

protected:

	/** Turns off overlap events aboard, validates the collision setup, and starts watching for its level streaming out */
	virtual void BeginPlay() override;

	/** Lets riders go when the vehicle is destroyed while the world keeps running */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

	/** Returns the simulated hull */
	FORCEINLINE UPrimitiveComponent* GetHull() const { return Hull; }

	/** Returns the component that runs the vehicle's parts */
	FORCEINLINE URafVehiclePartsComponent* GetParts() const { return Parts; }

	/** Returns how far below airborne riders a floor of the vehicle is searched for */
	FORCEINLINE float GetPassengerStayBasedInAirHeight() const { return PassengerStayBasedInAirHeight; }

private:

	/** Every machine: lets every character based on the vehicle go with its velocity, walking or falling, while the hull still exists */
	void ReleaseRiders();

	/** Lets riders go when the vehicle's level starts streaming out: by EndPlay, its hull is already unregistered and has no velocity to hand over */
	void OnPreLevelRemovedFromWorld(ULevel* RemovedLevel, UWorld* RemovedFromWorld);

	/** Binding to FWorldDelegates::PreLevelRemovedFromWorld while the vehicle plays */
	FDelegateHandle LevelRemovedHandle;
};
