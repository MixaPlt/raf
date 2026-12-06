#pragma once

#include "CoreMinimal.h"
#include "RafVehicle.h"
#include "RafGreyboxVehicle.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class URafAirVolumeComponent;
class URafLadderComponent;
class URafToggleInteractableComponent;
class URafVehicleSeatComponent;
class URafVehicleTestMotionComponent;
class URafVehicleUprightComponent;

/**
 *  Ready-to-place test vehicle: a closed room with a sliding door at the back, floating like a
 *  submarine and moved around by a test motion component. Built from engine cubes, so it needs no assets.
 *  Players open and close the door through the interaction system, climb a ladder onto a shelf in the front left corner,
 *  and take the helm at the console on the front wall.
 *  Its hull is a box sized in code: the constructor swaps the base class's static mesh hull for a UBoxComponent.
 *  BP_GreyboxVehicle (Content/Vehicles) mounts four BP_Thruster engines, each with its own switch, and turns the test
 *  motion's drift off, keeping only its self-righting.
 */
UCLASS()
class ARafGreyboxVehicle : public ARafVehicle
{
	GENERATED_BODY()

	/** Moves the vehicle around for testing */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafVehicleTestMotionComponent> TestMotion;

	/** Keeps the vehicle level, so a test run doesn't end upside down */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafVehicleUprightComponent> Upright;

	/** Lights the room, which is closed apart from the doorway */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UPointLightComponent> InteriorLight;

	/** Sliding door in the doorway */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> Door;

	/** Opens and closes the door when players interact with it. On means open. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafToggleInteractableComponent> DoorToggle;

	/** Box over the ladder that interaction traces hit, since the rungs have no collision */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UBoxComponent> LadderVolume;

	/** The ladder up to the shelf, at its foot */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafLadderComponent> Ladder;

	/** The helm: a seat behind the console at the front wall. BP_GreyboxVehicle's links carry its outputs to the thrusters. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafVehicleSeatComponent> Helm;

	/** The room's air. Outside it is water, in a level with a world generator. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafAirVolumeComponent> AirVolume;

	/** Shape of the room's air: the inside, out to the walls' outer faces */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UBoxComponent> AirVolumeBox;

public:

	/** Constructor */
	ARafGreyboxVehicle(const FObjectInitializer& ObjectInitializer);

	/** Puts the door where its state says, so the editor shows it too */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:

	/** Starts following the door's state */
	virtual void BeginPlay() override;

private:

	/** Adds one box-shaped piece of the room, centred at Center relative to the hull */
	UStaticMeshComponent* AddPiece(FName Name, UStaticMesh* Cube, const FVector& Center, const FVector& Size);

	/** Moves the door when it opens or closes */
	UFUNCTION()
	void OnDoorToggled(bool bIsOpen);

	/** Puts the door in its open or closed spot */
	void UpdateDoor();

	/** Door position, relative to the hull, while closed */
	FVector DoorClosedLocation = FVector::ZeroVector;

	/** Door position, relative to the hull, while open */
	FVector DoorOpenLocation = FVector::ZeroVector;
};
