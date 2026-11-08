#pragma once

#include "CoreMinimal.h"
#include "Engine/LocalPlayer.h"
#include "RafLocalPlayer.generated.h"

/**
 *  Raf's local player, set as LocalPlayerClassName in Config/DefaultEngine.ini.
 *
 *  In development builds it sends a stable test key when it logs in to a server, which the world save keeps the
 *  player's record under (see Source/Raf/Save): PIE-<window> in PIE, where window 0 is the listen server's, or the
 *  value of -RafPlayerKey=<key> on the command line. PIE and the Null online subsystem give players new IDs every
 *  run, so without it no player would find their record. Shipping builds send nothing, and the server goes by the
 *  platform ID, such as the Steam ID.
 */
UCLASS()
class URafLocalPlayer : public ULocalPlayer
{
	GENERATED_BODY()

public:

	/** Adds the test player key in development builds */
	virtual FString GetGameLoginOptions() const override;
};
