// Copyright Epic Games, Inc. All Rights Reserved.

#include "RafGameMode.h"
#include "RafSaveSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"
#include "Raf.h"

#if WITH_EDITOR
#include "RafSaveEditorSettings.h"
#endif

ARafGameMode::ARafGameMode()
{
	// stub
}

void ARafGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this);
	if (!Saves)
	{
		return;
	}

	FString WorldName = UGameplayStatics::ParseOption(Options, URafSaveSubsystem::WorldOption);
	bool bPIEWorld = false;

#if WITH_EDITOR
	// PIE playing a map directly continues that map's own world, so test levels don't mix. Through the main menu,
	// Host and Load name the world instead
	if (WorldName.IsEmpty() && GetWorld()->IsPlayInEditor())
	{
		const URafSaveEditorSettings* const EditorSettings = GetDefault<URafSaveEditorSettings>();
		const FString PIEWorld = EditorSettings->PIEWorld.TrimStartAndEnd();
		if (EditorSettings->bSaveInPIE && !PIEWorld.IsEmpty())
		{
			const FString MapShortName = FPackageName::GetShortName(UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()));
			WorldName = FString::Printf(TEXT("%s_%s"), *PIEWorld, *MapShortName);
			bPIEWorld = true;
		}
	}
#endif

	Saves->BeginWorld(GetWorld(), URafSaveSubsystem::MakeWorldId(WorldName), bPIEWorld);
}

void ARafGameMode::StartPlay()
{
	// everything begins play here, so the save restores over the actors' defaults
	Super::StartPlay();

	URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this);
	if (Saves && Saves->IsWaitingToApply())
	{
		Saves->ApplyWorld();

		// players who logged in while the world waited, such as the host, whose pawn the engine spawns before BeginPlay
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* const PlayerController = It->Get();
			if (PlayerController && !PlayerController->GetPawn())
			{
				HandleStartingNewPlayer(PlayerController);
			}
		}
	}

	if (AutosaveInterval > 0.0f && Saves && Saves->IsSaving())
	{
		GetWorldTimerManager().SetTimer(AutosaveTimer, this, &ARafGameMode::Autosave, AutosaveInterval, true);
	}
}

bool ARafGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// a pawn spawned now would stand at a Player Start, with the level's default inventory
	const URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this);
	if (Saves && Saves->IsWaitingToApply())
	{
		return false;
	}

	return Super::PlayerCanRestart_Implementation(Player);
}

void ARafGameMode::RestartPlayer(AController* NewPlayer)
{
	URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this);

	FTransform SavedTransform;
	if (NewPlayer && Saves && Saves->GetPlayerSpawnTransform(NewPlayer, SavedTransform))
	{
		RestartPlayerAtTransform(NewPlayer, SavedTransform);

		if (!NewPlayer->GetPawn())
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: couldn't spawn '%s' where they were saved, at %s, so they start at a Player Start"),
				*NewPlayer->GetName(), *SavedTransform.GetLocation().ToString());
			Super::RestartPlayer(NewPlayer);
		}
	}
	else
	{
		Super::RestartPlayer(NewPlayer);
	}

	// inventories come back even when the saved spot couldn't be used
	if (Saves && NewPlayer && NewPlayer->GetPawn())
	{
		Saves->ApplyPlayer(NewPlayer);
	}
}

FString ARafGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);

	if (Error.IsEmpty())
	{
		if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
		{
			Saves->AddPlayer(NewPlayerController, UniqueId, Options);
		}
	}

	return Error;
}

void ARafGameMode::Logout(AController* Exiting)
{
	if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
	{
		Saves->RemovePlayer(Exiting);
	}

	Super::Logout(Exiting);
}

void ARafGameMode::Autosave()
{
	if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
	{
		Saves->SaveWorld(TEXT("autosave"));
	}
}
