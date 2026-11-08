#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RafOnlineSettings.generated.h"

/**
 *  Settings for hosting and joining games, in Project Settings > Game > Raf Online.
 *  Saved to Config/DefaultGame.ini.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Raf Online"))
class URafOnlineSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:

	/** Map that Host opens as a listen server */
	UPROPERTY(Config, EditAnywhere, Category="Session")
	TSoftObjectPtr<UWorld> GameMap;

	/** Most players in one game, host included. 0 means no limit, although Steam still caps a lobby at 250. */
	UPROPERTY(Config, EditAnywhere, Category="Session", meta=(ClampMin=0, ClampMax=250))
	int32 MaxPlayers = 0;
};
