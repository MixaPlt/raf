#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tasks/Task.h"
#include "UObject/ObjectKey.h"
#include "RafSaveTypes.h"
#include "RafSaveSubsystem.generated.h"

class AActor;
class AController;
class APlayerController;

/** Broadcast on the server right before the world save gathers its records */
DECLARE_MULTICAST_DELEGATE(FRafGatheringWorldSignature);
class UWorld;
class URafSaveComponent;
class URafWorldSaveGame;
struct FUniqueNetIdRepl;

/**
 *  The world save: saves the world the server plays, and restores it the next time that world is played. One file
 *  per world, Saved/SaveGames/Worlds/<world>/World.sav, read and written only on the server. Clients get the
 *  restored state through replication, like late joiners.
 *
 *  It keeps actors with a Raf Save component (URafSaveComponent), the placed ones that were destroyed, and a record
 *  for every player who has played the world (FRafSavedPlayer), so a player who returns gets their place and
 *  inventories back, aboard their vehicle if they were on one.
 *
 *  ARafGameMode drives it: BeginWorld when the map starts, ApplyWorld once everything has begun play, and the
 *  player functions as players join and leave. It saves by itself when the world begins tearing down, which covers
 *  Leave Session, Quit Game, closing the window and stopping PIE.
 */
UCLASS()
class URafSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	/** URL option that names the world to play, as in ?World=Default */
	static const TCHAR* WorldOption;

	/** Login option a development build sends a test player key in (see URafLocalPlayer) */
	static const TCHAR* PlayerKeyOption;

	/** Returns the world save of WorldContext's game instance, or null */
	static URafSaveSubsystem* Get(const UObject* WorldContext);

	/** Returns the file a world saves to: Saved/SaveGames/Worlds/<WorldId>/World.sav */
	static FString GetWorldFilePath(const FString& WorldId);

	/** Turns a name into a world ID that works as a folder name: letters, digits, - and _ only. Empty when nothing is left. */
	static FString MakeWorldId(const FString& Name);

	/** Returns an ID for a new world: World_<n>, numbered after the highest one saved */
	static FString MakeNewWorldId();

	/** Lists the saved worlds the main menu offers, most recently played first. PIE's own worlds and saves that can't be read are left out. */
	static void ListWorlds(TArray<FRafWorldInfo>& OutWorlds);

	/** Reads what the main menu shows about one saved world. Returns false when it has no save that can be read. */
	static bool GetWorldInfo(const FString& WorldId, FRafWorldInfo& OutInfo);

	//~ Begin USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	//~ End USubsystem

	/**
	 *  Server: opens InWorldId for InWorld, loading its save or starting a new world. An empty ID plays without saving.
	 *  bPIEWorld marks a new world as PIE's own, made by playing a map directly, which the main menu doesn't list.
	 */
	void BeginWorld(UWorld* InWorld, const FString& InWorldId, bool bPIEWorld = false);

	/** True between BeginWorld and ApplyWorld, while players wait for the world to be restored */
	bool IsWaitingToApply() const { return bWaitingToApply; }

	/** Server: returns the open world's saved world generator seed, or 0 when it has none yet, so the terrain comes back the same */
	int32 GetSavedSeed() const;

	/** Server: restores the loaded world's actors. Call once everything has begun play, before players spawn. */
	void ApplyWorld();

	/** Server: remembers the key the save knows a joining player by: a test key from their login options in development builds, else their platform ID */
	void AddPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId, const FString& Options);

	/** Server: forgets a player who left. Their record was stored before their pawn went. */
	void RemovePlayer(AController* Player);

	/** Server: returns where a returning player's pawn should spawn, when they have a saved place they haven't been given back yet */
	bool GetPlayerSpawnTransform(const AController* Player, FTransform& OutTransform) const;

	/** Server: restores a returning player's saved fields, such as their inventories, and their view onto their new pawn. Once per visit. */
	void ApplyPlayer(AController* Player);

	/** Server: stores a player's record from their pawn, for example when they leave */
	void StorePlayer(AController* Player);

	/** Server: saves the world. The file is written in the background unless bWaitForWrite. Returns false when nothing was saved. */
	bool SaveWorld(const TCHAR* Reason, bool bWaitForWrite = false);

	/** Server: called by Raf Save components when they begin play */
	void RegisterSaveComponent(URafSaveComponent& Component);

	/** Server: called by Raf Save components when they end play. bDestroyed is true when their actor was destroyed. */
	void UnregisterSaveComponent(URafSaveComponent& Component, bool bDestroyed);

	/** Returns true while a world is open and saving on this machine */
	bool IsSaving() const;

	/** Returns the open world's ID, or empty */
	const FString& GetWorldId() const { return WorldId; }

	/** Returns the open world's save, or null */
	const URafWorldSaveGame* GetSave() const { return Save; }

	/** Returns what the save is doing, or why it isn't saving, for debug text */
	const FString& GetStatus() const { return Status; }

	/** Returns when the world was last saved this session and why, or empty */
	const FString& GetLastSaveText() const { return LastSaveText; }

	/** Lists the Raf Save components in the open world */
	void GetSaveComponents(TArray<URafSaveComponent*>& OutComponents) const;

	/** Returns the key the save knows a player by, or empty */
	FString GetPlayerKey(const AController* Player) const;

	/**
	 *  Writes the state of an actor whose state another object saves, such as a megastructure, which the world generator
	 *  saves by region: Actor's own SaveGame fields into OutFields, and the SaveGame fields of its components and of the
	 *  actors attached to it into OutObjects, by key, as a record does (see FRafSavedObject), apart from its transform.
	 *  Unlike a record, it takes in attached actors that have a Raf Save of their own, such as a container: register
	 *  Actor with RegisterSavedByOther, so the save keeps no record of those. Pawns a player controls at the time stay
	 *  out, since they're saved with their players; other pawns, such as a creature, go in like any attached actor.
	 *  Each attached actor needs a mount component of its own, and Actor's class must make them again, so
	 *  ReadActorState finds them.
	 */
	static void WriteActorState(AActor& Actor, TArray<uint8>& OutFields, TArray<FRafSavedObject>& OutObjects);

	/**
	 *  Restores what WriteActorState wrote into Actor, then runs IRafSaveable's OnRafLoaded on the actor and on each
	 *  object restored, in that order, as the world save does for the actors it restores. Last, it broadcasts OnLoaded
	 *  on the Raf Save of each attached actor restored that has one, which has no record of its own to be restored from,
	 *  but not on one of Actor's own, which the save leaves out. Call it on the server once the actor has begun play, so
	 *  BeginPlay's defaults are there to be replaced and attached actors exist. Objects with no saved state keep theirs.
	 */
	static void ReadActorState(AActor& Actor, const TArray<uint8>& Fields, const TArray<FRafSavedObject>& Objects);

	/**
	 *  Broadcast on the server right before the world save gathers its records, so an object that keeps other objects'
	 *  state in its own SaveGame fields can bring it up to date: the world generator, its megastructures' states
	 */
	FRafGatheringWorldSignature OnGatheringWorld;

	/**
	 *  Server: marks Actor as one whose state another object saves through WriteActorState, such as a megastructure.
	 *  The save then keeps no record of it, or of any actor attached to it, even one with its own Raf Save, since their
	 *  state is in the other object's. Until UnregisterSavedByOther, or the actor goes.
	 */
	void RegisterSavedByOther(AActor& Actor);

	/** Server: undoes RegisterSavedByOther */
	void UnregisterSavedByOther(AActor& Actor);

	/** Returns true when Actor, or an actor it's attached to, is registered as saved by another object */
	bool IsSavedByOther(const AActor& Actor) const;

private:

	/** Returns true when a world is open, restored, and allowed to save */
	bool CanSave() const;

	/** Forgets the open world without saving it */
	void EndWorld();

	/** Waits until every file write has finished */
	void WaitForWrites();

	/** Saves the open world while it's still whole, before its actors are destroyed and its players disconnected */
	void HandleWorldBeginTearDown(UWorld* TearingDownWorld);

	/** Copies the world's current state into Save */
	void GatherWorld();

	/** Restores a record onto an actor: transform, velocities and SaveGame fields, then the load hooks */
	void RestoreActor(AActor& Actor, const FRafSavedActor& Record, bool bReadActorFields);

	/** Spawns a saved actor again from its class, then restores it. Null when it can't. */
	AActor* SpawnSavedActor(UWorld& InWorld, const FRafSavedActor& Record);

	/** Returns the actor with a Raf Save that has this ID, or null */
	AActor* FindSavedActor(const FRafSaveId& Id) const;

	/** Returns the key the save knows a player by, or null */
	const FString* FindPlayerKey(const AController* Player) const;

	/** Returns a player's record when it hasn't been restored onto a pawn yet this visit, or null */
	const FRafSavedPlayer* FindRecordToRestore(const AController* Player) const;

	/**
	 *  In a level with a world generator, holds a restored character, or a physics body with gravity, still until the
	 *  terrain under it has collision. Terrain is built at runtime, a little after play starts, so they'd fall through
	 *  it otherwise. The velocities are given back when it's let go.
	 */
	void HoldUntilGround(AActor& Actor, const FVector& LinearVelocity, const FVector& AngularVelocity);

	/** Lets go of the held actors whose ground has collision now, or that waited too long */
	void UpdateHeldActors();

	/** Returns true when there's static ground below the actor within URafSaveSettings::GroundCheckDistance */
	bool HasGroundBelow(const AActor& Actor) const;

	/** An actor HoldUntilGround holds */
	struct FHeldActor
	{
		/** The held actor */
		TWeakObjectPtr<AActor> Actor;

		/** True for a character, whose movement is off; false for a body, whose simulation is off */
		bool bCharacter = false;

		/** World time when the hold began */
		double StartTime = 0.0;

		/** Velocities a body gets back when it's let go */
		FVector LinearVelocity = FVector::ZeroVector;
		FVector AngularVelocity = FVector::ZeroVector;
	};

	/** The open world's save. Null when this session isn't saved. */
	UPROPERTY()
	TObjectPtr<URafWorldSaveGame> Save;

	/** World being played. Only the server has one. */
	TWeakObjectPtr<UWorld> World;

	/** ID of the open world, which names its folder */
	FString WorldId;

	/** True from BeginWorld until ApplyWorld */
	bool bWaitingToApply = false;

	/** The world's play time when it was opened, in seconds */
	double PlayTimeAtStart = 0.0;

	/** What the save is doing, or why it isn't saving */
	FString Status;

	/** When the world was last saved this session, and why */
	FString LastSaveText;

	/** Raf Save components in the open world */
	TArray<TWeakObjectPtr<URafSaveComponent>> SaveComponents;

	/** Records of placed actors that weren't in the level when the world was restored, by name. Restored if they turn up, and kept otherwise. */
	TMap<FName, FRafSavedActor> PendingPlacedActors;

	/** Records of spawned actors that couldn't be spawned again, such as ones whose class is gone. Kept as they were. */
	TArray<FRafSavedActor> UnspawnedActors;

	/** Actors whose state, and their attached actors', another object saves (RegisterSavedByOther) */
	TSet<TWeakObjectPtr<AActor>> ActorsSavedByOthers;

	/** Key of every player in the game */
	TMap<TObjectKey<AController>, FString> PlayerKeys;

	/** Keys of the players whose record was restored this visit, so respawning doesn't restore it again */
	TSet<FString> AppliedPlayers;

	/** True when the open world has a world generator, whose terrain restored actors wait for */
	bool bWaitForGround = false;

	/** Actors waiting for their ground */
	TArray<FHeldActor> HeldActors;

	/** Timer for UpdateHeldActors, running while actors wait */
	FTimerHandle HoldTimer;

	/** Last file write started. Writes run one after another, in order. */
	UE::Tasks::FTask LastWrite;

	/** Handle of the world teardown hook */
	FDelegateHandle TearDownHandle;
};
