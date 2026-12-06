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

/**
 *  The first megastructure, a test structure: a closed room, 12 x 6 x 3.6 m inside, with a sliding door in one end
 *  wall, built from engine cubes, so it needs no assets. Its origin is the middle of its floor's underside, which stands
 *  on its pocket's floor. The floor is thicker than the walls: the mesh bevels the rock where the pocket's floor meets
 *  its walls, and the few tenths of a meter of that bevel that reach under the room's edge stay under the floor.
 *  Players open and close the door through the interaction system; the door starts closed and jumps aside when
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

	/** Starts following the door's state */
	virtual void BeginPlay() override;

private:

	/** Adds one box-shaped piece of the room, centered at Center relative to the floor's underside */
	UStaticMeshComponent* AddPiece(FName Name, UStaticMesh* Cube, const FVector& Center, const FVector& Size);

	/** Moves the door when it opens or closes, and on the server keeps the state for the world save */
	UFUNCTION()
	void OnDoorToggled(bool bIsOpen);

	/** Puts the door in its open or closed spot */
	void UpdateDoor();

	/** Door position, relative to the floor's underside, while closed */
	FVector DoorClosedLocation = FVector::ZeroVector;

	/** Door position, relative to the floor's underside, while open */
	FVector DoorOpenLocation = FVector::ZeroVector;
};
