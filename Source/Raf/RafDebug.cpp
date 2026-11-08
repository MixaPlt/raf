// Development console commands that aren't tied to one gameplay system. None of this exists in shipping builds, and
// raf.Debug.ExecOn exists only in the editor, since it drives PIE windows.

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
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

	/** The movement cheats the host can put on any player, the same ones as the engine's ghost, fly and walk */
	enum class EMovementCheat : uint8
	{
		Ghost,
		Fly,
		Walk,
	};

	/**
	 *  Puts a movement cheat on the player at an index in join order (0 is the host), from the host, so it needs no
	 *  EnableCheats or ServerExec on the player's side. It does what UCheatManager does: the cheat runs on the server's
	 *  copy of the character and, through ACharacter's client RPC, on the owning client's, so the two agree.
	 */
	void ApplyMovementCheat(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar, EMovementCheat Cheat, const TCHAR* CommandName)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			Ar.Logf(TEXT("%s changes a player on the server, so it only runs on the host. Use it in the host's window."), CommandName);
			return;
		}

		const int32 PlayerIndex = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;

		// players in the order they joined; the host comes first
		const AGameStateBase* const GameState = World->GetGameState();
		const APlayerState* const PlayerState = (GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)) ? GameState->PlayerArray[PlayerIndex].Get() : nullptr;
		ACharacter* const Character = PlayerState ? Cast<ACharacter>(PlayerState->GetPawn()) : nullptr;
		if (!Character)
		{
			Ar.Logf(TEXT("%s: player %d has no character. Players are numbered in join order, 0 is the host."), CommandName, PlayerIndex);
			return;
		}

		// the client RPCs run locally for the host's own character, so the server only applies them itself for others
		switch (Cheat)
		{
		case EMovementCheat::Ghost:
			Character->ClientCheatGhost();
			if (!Character->IsLocallyControlled())
			{
				Character->ClientCheatGhost_Implementation();
			}
			break;
		case EMovementCheat::Fly:
			Character->ClientCheatFly();
			if (!Character->IsLocallyControlled())
			{
				Character->ClientCheatFly_Implementation();
			}
			break;
		case EMovementCheat::Walk:
			Character->ClientCheatWalk();
			if (!Character->IsLocallyControlled())
			{
				Character->ClientCheatWalk_Implementation();
			}
			break;
		}

		// Walk puts back the speed the character's Blueprint sets, Ghost and Fly set one only when given
		UCharacterMovementComponent* const Movement = Character->GetCharacterMovement();
		const UCharacterMovementComponent* const MovementTemplate = Movement ? Cast<UCharacterMovementComponent>(Movement->GetArchetype()) : nullptr;
		float NewFlySpeed = -1.0f;
		if (Cheat == EMovementCheat::Walk)
		{
			NewFlySpeed = MovementTemplate ? MovementTemplate->MaxFlySpeed : -1.0f;
		}
		else if (Args.Num() > 1)
		{
			NewFlySpeed = FCString::Atof(*Args[1]);
			if (NewFlySpeed <= 0.0f)
			{
				Ar.Logf(TEXT("%s: the fly speed must be above 0 cm/s, so it stays %.0f"), CommandName, Movement ? Movement->MaxFlySpeed : 0.0f);
				NewFlySpeed = -1.0f;
			}
		}

		// both the server's copy and the player's own must move at the same speed, or the server corrects the player
		if (Movement && NewFlySpeed > 0.0f)
		{
			Movement->MaxFlySpeed = NewFlySpeed;
			if (ARafPlayerController* const PlayerController = Cast<ARafPlayerController>(Character->GetController()))
			{
				PlayerController->ClientDebugSetMaxFlySpeed(NewFlySpeed);
			}
		}

		const FString Message = FString::Printf(TEXT("%s: applied to player %d ('%s'), fly speed %.0f cm/s"),
			CommandName, PlayerIndex, *PlayerState->GetPlayerName(), Movement ? Movement->MaxFlySpeed : 0.0f);
		UE_LOG(LogRaf, Display, TEXT("%s"), *Message);
		Ar.Log(Message);
	}

	void Ghost(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		ApplyMovementCheat(Args, World, Ar, EMovementCheat::Ghost, TEXT("raf.Debug.Ghost"));
	}

	void Fly(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		ApplyMovementCheat(Args, World, Ar, EMovementCheat::Fly, TEXT("raf.Debug.Fly"));
	}

	void Walk(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		ApplyMovementCheat(Args, World, Ar, EMovementCheat::Walk, TEXT("raf.Debug.Walk"));
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice GhostCommand(
		TEXT("raf.Debug.Ghost"),
		TEXT("raf.Debug.Ghost [player index] [fly speed]: host only. Noclip for a player: no collision, flying, at the fly speed in cm/s if given. Player 0 (the default) is the host, 1 the first client to join. raf.Debug.Walk ends it."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Ghost));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice FlyCommand(
		TEXT("raf.Debug.Fly"),
		TEXT("raf.Debug.Fly [player index] [fly speed]: host only. Lets a player fly, with collision, at the fly speed in cm/s if given. Player 0 (the default) is the host. raf.Debug.Walk ends it."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Fly));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice WalkCommand(
		TEXT("raf.Debug.Walk"),
		TEXT("raf.Debug.Walk [player index]: host only. Ends raf.Debug.Ghost and raf.Debug.Fly: collision on, falling, and the character's own fly speed back. Player 0 (the default) is the host."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Walk));
}

#endif // !UE_BUILD_SHIPPING
