#include "RafLocalPlayer.h"
#include "RafSaveSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

FString URafLocalPlayer::GetGameLoginOptions() const
{
	FString Options = Super::GetGameLoginOptions();

#if !UE_BUILD_SHIPPING
	FString Key;
	if (!FParse::Value(FCommandLine::Get(), TEXT("RafPlayerKey="), Key))
	{
		// a PIE window keeps its number from one run to the next, unlike its Null subsystem ID
		const UGameInstance* const GameInstance = GetGameInstance();
		const FWorldContext* const Context = GameInstance ? GameInstance->GetWorldContext() : nullptr;
		if (Context && Context->WorldType == EWorldType::PIE)
		{
			Key = FString::Printf(TEXT("PIE-%d"), Context->PIEInstance);
		}
	}

	if (!Key.IsEmpty())
	{
		// the engine adds the options to the login URL, which joins them with '?'
		Options += FString::Printf(TEXT("%s%s=%s"), Options.IsEmpty() ? TEXT("") : TEXT("?"), URafSaveSubsystem::PlayerKeyOption, *Key);
	}
#endif

	return Options;
}
