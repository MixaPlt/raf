#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "RafSaveTypes.h"
#include "RafWorldSaveGame.generated.h"

/**
 *  Everything a world keeps between sessions: its saved actors, which placed actors are gone, and every player's
 *  record. URafSaveSubsystem writes it on the server to Saved/SaveGames/Worlds/<world>/World.sav, through the
 *  engine's save game format (UGameplayStatics::SaveGameToMemory).
 *
 *  Objects' own state is stored as their SaveGame fields (UPROPERTY(SaveGame), or the SaveGame checkbox on a
 *  Blueprint variable), written by WriteFields. Fields are saved by name, so adding or removing one keeps old
 *  saves working: a missing field keeps its default, and an unknown one is skipped.
 */
UCLASS()
class URafWorldSaveGame : public USaveGame
{
	GENERATED_BODY()

public:

	/** Version of Raf's save format this was written with (ERafSaveVersion) */
	UPROPERTY()
	int32 SaveVersion = ERafSaveVersion::None;

	/** Name of the world, shown in logs and later in the main menu */
	UPROPERTY()
	FString WorldName;

	/** Package of the map the world plays on, such as /Game/ThirdPerson/Lvl_ThirdPerson */
	UPROPERTY()
	FString MapPackage;

	/** Time played in this world, in seconds */
	UPROPERTY()
	double PlayTime = 0.0;

	/** Seed of the level's world generator, so the terrain comes back the same. 0 when the level has none. */
	UPROPERTY()
	int32 Seed = 0;

	/** True for a world that PIE made by playing a map directly. The main menu doesn't list these. */
	UPROPERTY()
	bool bPIEWorld = false;

	/** When the world was last saved, in UTC */
	UPROPERTY()
	FDateTime LastSaved;

	/** Actors with a Raf Save component */
	UPROPERTY()
	TArray<FRafSavedActor> Actors;

	/** Names of placed actors with a Raf Save component that were destroyed during play, such as picked-up drops */
	UPROPERTY()
	TArray<FName> DestroyedPlacedActors;

	/** Player records by player key: the platform ID such as STEAM:<id>, or a test key in development builds */
	UPROPERTY()
	TMap<FString, FRafSavedPlayer> Players;

	/** Writes Object's SaveGame fields, with the engine versions they were written with, so later builds can read them */
	static void WriteFields(const UObject& Object, TArray<uint8>& OutData);

	/** Restores Object's SaveGame fields from Data written by WriteFields. Returns false when Data couldn't be read. */
	static bool ReadFields(UObject& Object, const TArray<uint8>& Data);

	/** Returns true when Class has any SaveGame field */
	static bool HasSaveGameFields(const UStruct* Class);
};
