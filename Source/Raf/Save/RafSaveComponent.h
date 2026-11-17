#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafSaveTypes.h"
#include "RafSaveComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FRafSaveLoadedSignature);

/**
 *  Saves its actor with the world. Add it in a C++ constructor or the Blueprint Components panel; ARafVehicle and
 *  ARafItemDrop have one as "Save".
 *
 *  On the server, the world save (URafSaveSubsystem) keeps:
 *  - the actor's transform, and its root's velocities when the root simulates physics
 *  - the SaveGame fields of the actor and of its components (UPROPERTY(SaveGame), or the SaveGame checkbox on a
 *    Blueprint variable)
 *  - the same for actors attached to it that have no Raf Save of their own, such as attachments mounted with
 *    Child Actor components
 *
 *  Actors placed in the level are found again by name, and placed actors that were destroyed stay destroyed.
 *  Actors spawned during play are spawned again from their class, and keep the ID held here. Players' pawns are
 *  saved with their players' records instead, so a Raf Save on a player's pawn is ignored.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafSaveComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/**
	 *  Called on the server after the world save restored the actor, once its SaveGame fields are back and its load
	 *  hooks (IRafSaveable) have run. An actor attached to a megastructure, such as a container in a room, is restored
	 *  with the megastructure instead, and this is called then (URafSaveSubsystem::ReadActorState).
	 */
	UPROPERTY(BlueprintAssignable, Category="Save")
	FRafSaveLoadedSignature OnLoaded;

	/** Saves the actor's transform, and its velocities when its root simulates physics. An actor attached to another follows its parent instead. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Save")
	bool bSaveTransform = true;

	/** Constructor */
	URafSaveComponent();

	/** Returns true when the actor was placed in the level, rather than spawned during play */
	bool IsPlacedInLevel() const;

	/** Returns the ID the world save knows the actor by: its name when placed in the level, an ID when spawned during play */
	FRafSaveId GetSaveId() const;

	/** Gives an actor spawned during play the ID it was saved with. The world save calls it when it spawns the actor again. */
	void SetSpawnedId(const FGuid& Id) { SpawnedId = Id; }

protected:

	/** On the server, registers with the world save, and gives an actor spawned during play its ID */
	virtual void BeginPlay() override;

	/** On the server, unregisters, and has the world save remember placed actors that were destroyed */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** ID of an actor spawned during play. Placed actors are found by name instead. */
	UPROPERTY(VisibleInstanceOnly, Transient, DuplicateTransient, Category="Save")
	FGuid SpawnedId;
};
