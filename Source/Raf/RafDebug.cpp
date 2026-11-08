// Development console commands that aren't tied to one gameplay system. Editor only: they work with PIE.

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

#if WITH_EDITOR

namespace RafDebug
{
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
}

#endif // WITH_EDITOR
