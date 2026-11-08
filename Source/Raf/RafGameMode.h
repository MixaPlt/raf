// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "RafGameMode.generated.h"

/**
 *  Simple GameMode for a third person game
 *
 *  Also drives the world save (URafSaveSubsystem, see Source/Raf/Save): it opens the world named by the travel
 *  URL's World option (or this PC's PIE world), holds players back until that world is restored, spawns
 *  returning players where they were saved, and autosaves.
 */
UCLASS(abstract)
class ARafGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafGameMode();

	/** Opens the world to save: the travel URL's World option, or in PIE this PC's PIE World setting */
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;

	/** Restores the saved world once everything has begun play, then spawns the players who waited for it, and starts autosaving */
	virtual void StartPlay() override;

	/** Holds players back until the saved world is restored */
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

	/** Spawns a returning player where they were saved, aboard their vehicle if they were on one, and gives them back their inventories */
	virtual void RestartPlayer(AController* NewPlayer) override;

	/** Tells the world save who the new player is */
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;

	/** Tells the world save the player left. Their record was stored before their pawn went (ARafPlayerController::PawnLeavingGame). */
	virtual void Logout(AController* Exiting) override;

protected:

	/** Time between autosaves. 0 turns autosaving off; the world still saves when a player leaves and when it closes. */
	UPROPERTY(EditAnywhere, Category="Save", meta=(Units="s", ClampMin="0"))
	float AutosaveInterval = 300.0f;

private:

	/** Saves the world on the autosave timer */
	void Autosave();

	/** Timer for Autosave */
	FTimerHandle AutosaveTimer;
};
