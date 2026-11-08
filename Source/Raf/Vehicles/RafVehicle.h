#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafVehicle.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class URafSaveComponent;
class URafVehiclePartsComponent;
struct FHitResult;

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
 *  Characters with a URafVehiclePassengerComponent that enter the BoardingVolume are bound to the
 *  vehicle: they stay based on it while jumping or falling, so they keep moving with it.
 */
UCLASS(Abstract)
class ARafVehicle : public AActor
{
	GENERATED_BODY()

	/** Simulated physics body of the vehicle. A static mesh component unless a C++ subclass swaps its class; only its simple collision is used. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UPrimitiveComponent> Hull;

	/** Characters inside this volume are bound to the vehicle. Make it cover the jump height above every walkable deck. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UBoxComponent> BoardingVolume;

	/** Runs the vehicle's parts, such as thrusters, and holds the links from controls to parts */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafVehiclePartsComponent> Parts;

	/** Saves the vehicle with the world: where it is, how it moves, and the state of its parts, attachments and doors */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafSaveComponent> Save;

protected:

	/** How far below an airborne passenger to look for this vehicle's floor before releasing them with the vehicle's velocity */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle|Passengers", meta=(ClampMin="0", Units="cm"))
	float PassengerStayBasedInAirHeight = 1000.f;

public:

	/** Name of the hull component. Pass it to FObjectInitializer::SetDefaultSubobjectClass to change the hull's type in a C++ subclass. */
	static const FName HullComponentName;

	/** Collision preset of the simulated hull */
	static const FName HullCollisionProfile;

	/** Collision preset for everything characters walk on and traces hit */
	static const FName PassengerCollisionProfile;

	/** Collision preset of the boarding volume */
	static const FName BoardingCollisionProfile;

	/** Constructor */
	ARafVehicle(const FObjectInitializer& ObjectInitializer);

	/** Keeps the moving vehicle out of the navmesh */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:

	/** Validates the collision setup and boards characters that are already inside */
	virtual void BeginPlay() override;

	/** Releases passengers when the vehicle is removed */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Boards characters entering the boarding volume */
	UFUNCTION()
	void OnBoardingVolumeBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	/** Releases characters leaving the boarding volume */
	UFUNCTION()
	void OnBoardingVolumeEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

public:

	/** Returns the simulated hull */
	FORCEINLINE UPrimitiveComponent* GetHull() const { return Hull; }

	/** Returns the boarding volume */
	FORCEINLINE UBoxComponent* GetBoardingVolume() const { return BoardingVolume; }

	/** Returns the component that runs the vehicle's parts */
	FORCEINLINE URafVehiclePartsComponent* GetParts() const { return Parts; }

	/** Returns how far below airborne passengers the vehicle floor is searched for */
	FORCEINLINE float GetPassengerStayBasedInAirHeight() const { return PassengerStayBasedInAirHeight; }
};
