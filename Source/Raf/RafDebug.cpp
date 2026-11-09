// Development console commands that aren't tied to one gameplay system. None of this exists in shipping builds, and
// raf.Debug.ExecOn exists only in the editor, since it drives PIE windows.

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"
#include "Raf.h"
#include "RafPlayerController.h"

#if !UE_BUILD_SHIPPING

namespace RafDebug
{
#if WITH_EDITOR
	/**
	 *  Runs a console command as the local player of another PIE window, as if typed in that window's console,
	 *  so one console can drive every player in a multiplayer test. Needs single-process PIE ("Run Under One
	 *  Process", the default), where every window's world lives in the editor.
	 */
	void ExecOn(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (Args.Num() < 2 || !GEngine)
		{
			Ar.Log(TEXT("Usage: raf.Debug.ExecOn <PIE instance> <command>. Instance 0 is the listen server's window, 1 the first client's."));
			return;
		}

		const int32 Instance = FCString::Atoi(*Args[0]);
		const FWorldContext* const Context = GEngine->GetWorldContextFromPIEInstance(Instance);
		UWorld* const TargetWorld = Context ? Context->World() : nullptr;
		APlayerController* const PlayerController = TargetWorld ? GEngine->GetFirstLocalPlayerController(TargetWorld) : nullptr;
		if (!PlayerController)
		{
			Ar.Logf(TEXT("raf.Debug.ExecOn: no PIE instance %d with a local player. Is PIE running in one process?"), Instance);
			return;
		}

		// the console splits arguments at spaces, so put the command back together
		const FString Command = FString::Join(TArrayView<const FString>(Args).RightChop(1), TEXT(" "));
		Ar.Logf(TEXT("raf.Debug.ExecOn: running '%s' in PIE instance %d"), *Command, Instance);
		PlayerController->ConsoleCommand(Command);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ExecOnCommand(
		TEXT("raf.Debug.ExecOn"),
		TEXT("raf.Debug.ExecOn <PIE instance> <command>: runs a console command as another PIE window's player, as if typed in its console. Instance 0 is the listen server's window, 1 the first client's. Single-process PIE only."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ExecOn));
#endif // WITH_EDITOR

	/**
	 *  Takes the player at an index in join order (0 is the host) out of their character into a spectator pawn that flies
	 *  through everything, or, when they're in noclip already, back into their character where the spectator is. Runs on
	 *  the host, so the player needs no cheats of their own.
	 */
	void Noclip(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			Ar.Log(TEXT("raf.Debug.Noclip changes a player on the server, so it only runs on the host. Use it in the host's window."));
			return;
		}

		const int32 PlayerIndex = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;

		// players in the order they joined; the host comes first
		const AGameStateBase* const GameState = World->GetGameState();
		const APlayerState* const PlayerState = (GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)) ? GameState->PlayerArray[PlayerIndex].Get() : nullptr;
		ARafPlayerController* const PlayerController = PlayerState ? Cast<ARafPlayerController>(PlayerState->GetPlayerController()) : nullptr;
		if (!PlayerController)
		{
			Ar.Logf(TEXT("raf.Debug.Noclip: no player %d with a Raf player controller. Players are numbered in join order, 0 is the host."), PlayerIndex);
			return;
		}

		const FString PlayerName = FString::Printf(TEXT("player %d ('%s')"), PlayerIndex, *PlayerState->GetPlayerName());
		FString Error;
		FString Message;

		if (PlayerController->IsNoclipping())
		{
			Message = PlayerController->EndNoclip(Error)
				? FString::Printf(TEXT("raf.Debug.Noclip: %s is back in their character"), *PlayerName)
				: FString::Printf(TEXT("raf.Debug.Noclip: %s stays in noclip: %s"), *PlayerName, *Error);
		}
		else
		{
			// 0 means the spectator's own speed
			const float Speed = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.0f;
			if (Speed < 0.0f)
			{
				Ar.Log(TEXT("raf.Debug.Noclip: the speed must be above 0 cm/s, or left out for the spectator's own"));
				return;
			}

			Message = PlayerController->BeginNoclip(Speed, Error)
				? FString::Printf(TEXT("raf.Debug.Noclip: %s is in noclip at %.0f cm/s"), *PlayerName, PlayerController->GetNoclipSpeed())
				: FString::Printf(TEXT("raf.Debug.Noclip: %s %s"), *PlayerName, *Error);
		}

		UE_LOG(LogRaf, Display, TEXT("%s"), *Message);
		Ar.Log(Message);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice NoclipCommand(
		TEXT("raf.Debug.Noclip"),
		TEXT("raf.Debug.Noclip [player index] [speed]: host only. Takes a player out of their character into a spectator pawn that flies through everything, at the speed in cm/s if given; the second call puts them back into their character where the spectator is. Player 0 (the default) is the host, 1 the first client to join."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Noclip));
}

#endif // !UE_BUILD_SHIPPING
