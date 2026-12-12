#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafMegastructure.generated.h"

class ARafMegastructure;

/** Broadcast on the server when a megastructure reports a change to its state */
DECLARE_MULTICAST_DELEGATE_OneParam(FRafMegastructureStateChanged, ARafMegastructure& /* Megastructure */);

/**
 *  A megastructure in the caves. The world generator spawns one on the server where the megastructure plan
 *  (FRafMegastructurePlan) puts a room, once a player comes near, and it replicates to every client, which carve
 *  the same pocket around it from the seed. The generator spawns one per region and never removes them during play.
 *
 *  They aren't saved as actors. The generator keeps their state under their region, as the world save keeps an
 *  actor's apart from its transform: the SaveGame fields of the megastructure, of its components and of the actors
 *  attached to it, such as containers or switches (ARafWorldGenerator::StoreMegastructureState). It brings that up to
 *  date whenever the world is saved, saves it with the world, and hands it back to the megastructure it spawns for
 *  the region, right after it begins play (URafSaveSubsystem::ReadActorState). A world brings back every megastructure
 *  it has spawned when it loads, so what players left inside has a floor, and always gets the generator's current
 *  class, standing where the plan puts it. A subclass builds the structure, and may call NotifyStateChanged on the
 *  server to send a change to clients at once and to whoever keeps its state (OnStateChanged). The first is
 *  ARafGreyboxRoom.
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

	/** Replicates the region */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Broadcast on the server by NotifyStateChanged. The world generator binds it for the megastructures it spawns, to keep their state at once. */
	FRafMegastructureStateChanged OnStateChanged;

protected:

	/**
	 *  On the server, for a megastructure the generator spawned: has the world save leave it and what's attached to it to
	 *  the generator (URafSaveSubsystem::RegisterSavedByOther)
	 */
	virtual void BeginPlay() override;

	/** On the server, gives it back to the world save */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 *  On the server, sends a change to clients at once and broadcasts OnStateChanged; the generator also brings every
	 *  megastructure's state up to date whenever the world is saved
	 */
	void NotifyStateChanged();

	/** Movable root, at the middle of the pocket's floor, that the structure's components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;

private:

	/** The region of the megastructure plan it stands in, its ID. Replicated once, for the debug views. */
	UPROPERTY(VisibleInstanceOnly, Replicated, Category="Megastructure")
	FIntVector Region = FIntVector::ZeroValue;

	/** Whether the world generator spawned it for the plan (SetRegion), on the server; the world save leaves those to the generator */
	bool bPlanned = false;
};
