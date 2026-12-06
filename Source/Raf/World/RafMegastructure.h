#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafSaveTypes.h"
#include "RafMegastructure.generated.h"

/**
 *  What players changed in one region's megastructure, kept by the world generator and saved with the world: the
 *  state the world save keeps for an actor, apart from its transform, which the megastructure plan decides
 */
USTRUCT()
struct FRafMegastructureState
{
	GENERATED_BODY()

	/** The region of the megastructure plan the megastructure stands in, which identifies it (see FRafMegastructures) */
	UPROPERTY(SaveGame)
	FIntVector Region = FIntVector::ZeroValue;

	/** The megastructure's own SaveGame fields, written by URafWorldSaveGame::WriteFields */
	UPROPERTY(SaveGame)
	TArray<uint8> Fields;

	/**
	 *  The SaveGame fields of its components and of the actors attached to it, such as containers, switches or
	 *  creatures, those with a Raf Save of their own included, but not pawns that players control, by key: a
	 *  component's name, an attached actor's mount, and that actor's components after it (Mount.Component). Only actors
	 *  the megastructure's class makes again, each on a mount of its own, get theirs back.
	 */
	UPROPERTY(SaveGame)
	TArray<FRafSavedObject> Objects;
};

/**
 *  A megastructure in the caves. The world generator spawns one on the server where the megastructure plan
 *  (FRafMegastructures) puts a room, once a player comes near, and it replicates to every client, which carve the same
 *  pocket around it from the seed. The generator spawns one per region and never removes them during play.
 *
 *  They aren't saved as actors. The generator keeps their state under their region, as the world save keeps an
 *  actor's apart from its transform: the SaveGame fields of the megastructure, of its components and of the actors
 *  attached to it, such as containers or switches (ARafWorldGenerator::StoreMegastructureState). It brings that up to
 *  date whenever the world is saved, saves it with the world, and hands it back to the megastructure it spawns for
 *  the region, right after it begins play (ReadState). A world brings back every megastructure it has spawned when it
 *  loads, so what players left inside has a floor, and always gets the generator's current class, standing where the
 *  plan puts it. A subclass builds the structure, and may call NotifyStateChanged on the server to send a change to
 *  clients at once. The first is ARafGreyboxRoom.
 *
 *  A placeable subclass (ARafModularMegastructure) can also stand in a level by hand, outside the plan. The generator
 *  doesn't know that one: its class has a Raf Save, and the world save keeps its state like any placed actor's.
 */
UCLASS(Abstract)
class ARafMegastructure : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafMegastructure();

	/** Returns the region of the megastructure plan it stands in */
	const FIntVector& GetRegion() const { return Region; }

	/**
	 *  Sets the region it stands in, which also marks it as one the world generator spawned and saves. The generator
	 *  calls it on the server, before FinishSpawning.
	 */
	void SetRegion(const FIntVector& InRegion) { Region = InRegion; bPlanned = true; }

	/** Returns whether the world generator spawned it for the megastructure plan, on the server */
	bool IsPlanned() const { return bPlanned; }

	/** Sets OutState to its state as the world save keeps an actor's, apart from its transform, under its region */
	void WriteState(FRafMegastructureState& OutState);

	/**
	 *  Restores State's fields into it, its components and the actors attached to it, then runs IRafSaveable's
	 *  OnRafLoaded on it and on each restored object, and broadcasts OnLoaded on the Raf Saves of the restored attached
	 *  actors that have one, as the world save does for the actors it restores (URafSaveSubsystem::ReadActorState). The
	 *  world generator calls it on the server right after FinishSpawning, once BeginPlay has set the defaults and
	 *  attached actors exist, in the same frame, so the state replicates with the spawn.
	 */
	void ReadState(const FRafMegastructureState& State);

	/** Replicates the region */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/**
	 *  On the server, for a megastructure the generator spawned: has the world save leave it and what's attached to it to
	 *  the generator (URafSaveSubsystem::RegisterSavedByOther), and checks that it fits the pocket the plan carved for it
	 */
	virtual void BeginPlay() override;

	/** On the server, gives it back to the world save */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 *  On the server, sends a change to clients at once and, for a megastructure the generator spawned, has the generator
	 *  keep its state now; the generator also brings every megastructure's state up to date whenever the world is saved
	 */
	void NotifyStateChanged();

	/** Movable root, at the middle of the pocket's floor, that the structure's components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;

private:

	/** The region of the megastructure plan it stands in, its ID. Replicated once, for the debug views. */
	UPROPERTY(VisibleInstanceOnly, Replicated, Category="Megastructure")
	FIntVector Region = FIntVector::ZeroValue;

	/** Whether the world generator spawned it for the plan (SetRegion), on the server; only those report their state */
	bool bPlanned = false;
};
