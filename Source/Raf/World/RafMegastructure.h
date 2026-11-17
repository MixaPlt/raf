#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafMegastructure.generated.h"

/** The saved state of one of a megastructure's components: its SaveGame fields */
USTRUCT()
struct FRafMegastructurePartState
{
	GENERATED_BODY()

	/** The component's name, which saved states find it by, so renaming a component drops its state from saves */
	UPROPERTY(SaveGame)
	FString Component;

	/** The component's SaveGame fields, written by URafWorldSaveGame::WriteFields */
	UPROPERTY(SaveGame)
	TArray<uint8> Fields;
};

/** What players changed in one region's megastructure, kept by the world generator and saved with the world */
USTRUCT()
struct FRafMegastructureState
{
	GENERATED_BODY()

	/** The region of the megastructure plan the megastructure stands in, which identifies it (see FRafMegastructures) */
	UPROPERTY(SaveGame)
	FIntVector Region = FIntVector::ZeroValue;

	/** The saved state of each of its components that has SaveGame fields */
	UPROPERTY(SaveGame)
	TArray<FRafMegastructurePartState> Parts;
};

/**
 *  A megastructure in the caves. The world generator spawns one on the server where the megastructure plan
 *  (FRafMegastructures) puts a room, once a player comes near, and it replicates to every client, which carve the same
 *  pocket around it from the seed. Only the generator spawns them, one per region, and it never removes them during
 *  play.
 *
 *  They aren't saved as actors. The generator keeps what players changed, the SaveGame fields of each component, under
 *  the region (ARafWorldGenerator::StoreMegastructureState), saves that with the world, and hands it back to the
 *  megastructure it spawns for the region, right after it begins play (ReadState). So a saved world always gets the
 *  generator's current class, standing where the plan puts it. A subclass builds the structure and calls
 *  NotifyStateChanged on the server whenever a component's saved state changes. The first is ARafGreyboxRoom.
 */
UCLASS(Abstract, NotPlaceable)
class ARafMegastructure : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafMegastructure();

	/** Returns the region of the megastructure plan it stands in */
	const FIntVector& GetRegion() const { return Region; }

	/** Sets the region it stands in. The world generator calls it on the server, before FinishSpawning. */
	void SetRegion(const FIntVector& InRegion) { Region = InRegion; }

	/** Sets OutState to the SaveGame fields of each component that has some, under its region */
	void WriteState(FRafMegastructureState& OutState) const;

	/**
	 *  Restores the components' SaveGame fields from State, by component name, then runs IRafSaveable's OnRafLoaded on
	 *  the actor and on each restored component that has it, as the world save does for the actors it restores. The
	 *  world generator calls it on the server right after FinishSpawning, once BeginPlay has set the defaults, in the
	 *  same frame, so the state replicates with the spawn. Returns false when part of it couldn't be read.
	 */
	bool ReadState(const FRafMegastructureState& State);

	/** Replicates the region */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** On the server, checks that the megastructure fits the pocket the plan carved for it */
	virtual void BeginPlay() override;

	/**
	 *  On the server, tells the world generator that a component's saved state changed, so the world save keeps it, and
	 *  sends the change to clients at once
	 */
	void NotifyStateChanged();

	/** Movable root, at the middle of the pocket's floor, that the structure's components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;

private:

	/** The region of the megastructure plan it stands in, its ID. Replicated once, for the debug views. */
	UPROPERTY(VisibleInstanceOnly, Replicated, Category="Megastructure")
	FIntVector Region = FIntVector::ZeroValue;
};
