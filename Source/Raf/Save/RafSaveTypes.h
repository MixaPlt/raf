#pragma once

#include "CoreMinimal.h"
#include "RafSaveTypes.generated.h"

/**
 *  Versions of Raf's world save format, stored in URafWorldSaveGame::SaveVersion. Add one above VersionPlusOne
 *  for each change to the format, and upgrade older saves where URafSaveSubsystem loads them. Adding or removing
 *  a SaveGame field doesn't need a new version: fields are saved by name.
 */
namespace ERafSaveVersion
{
	enum Type : int32
	{
		/** Never saved */
		None = 0,

		/** Actors, destroyed placed actors and player records */
		Initial = 1,

		// add new versions above this line
		VersionPlusOne,
		Latest = VersionPlusOne - 1
	};
}

/** How the world save finds an actor again: by name when it was placed in the level, by ID when it was spawned during play */
USTRUCT()
struct FRafSaveId
{
	GENERATED_BODY()

	/** Name of an actor placed in the level. None for actors spawned during play. */
	UPROPERTY()
	FName PlacedName;

	/** ID of an actor spawned during play */
	UPROPERTY()
	FGuid SpawnedId;

	/** Returns the ID of the placed actor named Name */
	static FRafSaveId ForPlaced(FName Name);

	/** Returns the ID of a spawned actor */
	static FRafSaveId ForSpawned(const FGuid& Id);

	/** Returns true when this names an actor */
	bool IsValid() const { return !PlacedName.IsNone() || SpawnedId.IsValid(); }

	/** Returns true for an actor placed in the level */
	bool IsPlaced() const { return !PlacedName.IsNone(); }

	/** Returns the placed actor's name or the spawned actor's ID, for logs and debug text */
	FString ToString() const;

	bool operator==(const FRafSaveId& Other) const { return PlacedName == Other.PlacedName && SpawnedId == Other.SpawnedId; }
	bool operator!=(const FRafSaveId& Other) const { return !(*this == Other); }

	friend uint32 GetTypeHash(const FRafSaveId& Id) { return HashCombine(GetTypeHash(Id.PlacedName), GetTypeHash(Id.SpawnedId)); }
};

/**
 *  The SaveGame fields of one object within a saved actor: a component, or an actor attached to it. Its members are
 *  SaveGame too, so these can also sit inside another object's SaveGame fields, as the world generator keeps its
 *  megastructures' state; the save file itself writes every field either way.
 */
USTRUCT()
struct FRafSavedObject
{
	GENERATED_BODY()

	/**
	 *  Where the object is within the saved actor: a component's name, such as DoorToggle. An attached actor is named
	 *  after the component it's attached to, and its components get that as a prefix, like part IDs: LeftEngine for a
	 *  thruster attachment, LeftEngine.Thruster for its part.
	 */
	UPROPERTY(SaveGame)
	FString Key;

	/** The object's SaveGame fields, written by URafWorldSaveGame::WriteFields */
	UPROPERTY(SaveGame)
	TArray<uint8> Data;
};

/** One saved actor: an actor with a Raf Save component (URafSaveComponent) */
USTRUCT()
struct FRafSavedActor
{
	GENERATED_BODY()

	/** How to find the actor again */
	UPROPERTY()
	FRafSaveId Id;

	/** Class to spawn the actor from. Only actors spawned during play have one. */
	UPROPERTY()
	FSoftClassPath Class;

	/** True when Transform was saved */
	UPROPERTY()
	bool bHasTransform = false;

	/** Where the actor was */
	UPROPERTY()
	FTransform Transform;

	/** True when the actor's root simulated physics, so its velocities were saved */
	UPROPERTY()
	bool bHasVelocity = false;

	/** Linear velocity of the root body, in cm/s */
	UPROPERTY()
	FVector LinearVelocity = FVector::ZeroVector;

	/** Angular velocity of the root body, in degrees per second */
	UPROPERTY()
	FVector AngularVelocity = FVector::ZeroVector;

	/** The actor's own SaveGame fields */
	UPROPERTY()
	TArray<uint8> Data;

	/** SaveGame fields of its components and of the actors attached to it */
	UPROPERTY()
	TArray<FRafSavedObject> Objects;
};

/** What the main menu shows about a saved world */
USTRUCT(BlueprintType)
struct FRafWorldInfo
{
	GENERATED_BODY()

	/** ID of the world: the name of its folder, and what the World URL option takes */
	UPROPERTY(BlueprintReadOnly, Category="Save")
	FString WorldId;

	/** Name players see, such as World 3 */
	UPROPERTY(BlueprintReadOnly, Category="Save")
	FString DisplayName;

	/** Package of the map the world plays on, such as /Game/World/Lvl_WorldGenTest */
	UPROPERTY(BlueprintReadOnly, Category="Save")
	FString MapPackage;

	/** Time played in the world, in seconds */
	UPROPERTY(BlueprintReadOnly, Category="Save")
	double PlayTime = 0.0;

	/** When the world was last saved, in UTC */
	UPROPERTY(BlueprintReadOnly, Category="Save")
	FDateTime LastSaved;
};

/** One player's record, which the world keeps while they're away */
USTRUCT()
struct FRafSavedPlayer
{
	GENERATED_BODY()

	/** The player's name when last saved, for logs and debug text */
	UPROPERTY()
	FString DisplayName;

	/** True when the pawn's place was saved */
	UPROPERTY()
	bool bHasTransform = false;

	/** Where the pawn was, in world space */
	UPROPERTY()
	FTransform Transform;

	/** Which way the player looked, in world space */
	UPROPERTY()
	FRotator ViewRotation = FRotator::ZeroRotator;

	/** Vehicle the player was aboard. Not valid when they weren't aboard one. */
	UPROPERTY()
	FRafSaveId Vehicle;

	/** Where the pawn was relative to Vehicle, so a player who returns after it moved comes back aboard */
	UPROPERTY()
	FTransform VehicleTransform;

	/** Which way the player looked relative to Vehicle */
	UPROPERTY()
	FQuat VehicleViewRotation = FQuat::Identity;

	/** The pawn's own SaveGame fields */
	UPROPERTY()
	TArray<uint8> PawnData;

	/** SaveGame fields of the pawn's components, such as Inventory and Hotbar */
	UPROPERTY()
	TArray<FRafSavedObject> Objects;
};
