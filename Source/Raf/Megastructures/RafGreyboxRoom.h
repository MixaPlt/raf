#pragma once

#include "CoreMinimal.h"
#include "RafMegastructure.h"
#include "RafGreyboxRoom.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class URafAirVolumeComponent;
class URafToggleInteractableComponent;
class URafToggleMoverComponent;

/**
 *  The first megastructure, a test structure: a closed room, 12 x 6 x 3.6 m inside, with a sliding door in one end
 *  wall, built from engine cubes, so it needs no assets. Its origin is the middle of its floor's underside, which stands
 *  on its pocket's floor. The floor is thicker than the walls: the mesh bevels the rock where the pocket's floor meets
 *  its walls, and the few tenths of a meter of that bevel that reach under the room's edge stay under the floor.
 *  Players open and close the door through the interaction system; the door starts closed and slides aside when
 *  opened, every player sees the same state, and the world save keeps it.
 *
 *  The world generator spawns it as is (its Megastructure Class); it isn't meant to be placed in a level.
 */
UCLASS(NotPlaceable)
class ARafGreyboxRoom : public ARafMegastructure
{
	GENERATED_BODY()

	/** Lights the room, which is closed apart from the doorway */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UPointLightComponent> InteriorLight;

	/** Sliding door in the doorway */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> Door;

	/** Opens and closes the door when players interact with it. On means open. Its state is saved under its name. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafToggleInteractableComponent> DoorToggle;

	/** Slides the door open and shut, following DoorToggle */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafToggleMoverComponent> DoorMover;

	/** The room's air. Outside it is water. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafAirVolumeComponent> AirVolume;

	/** Shape of the room's air: the inside, out to the walls' outer faces */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UBoxComponent> AirVolumeBox;

	/** Floor, walls, roof and door: visible, and the collision characters walk on */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> Pieces;

public:

	/** Constructor */
	ARafGreyboxRoom();

	/** Puts the door where its state says, so the editor shows it too */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:

	/** Starts keeping the door's state for the world save */
	virtual void BeginPlay() override;

private:

	/** Adds one box-shaped piece of the room, centered at Center relative to the floor's underside */
	UStaticMeshComponent* AddPiece(FName Name, UStaticMesh* Cube, const FVector& Center, const FVector& Size);

	/** On the server, keeps the door's state for the world save when it opens or closes */
	UFUNCTION()
	void OnDoorToggled(bool bIsOpen);
};
