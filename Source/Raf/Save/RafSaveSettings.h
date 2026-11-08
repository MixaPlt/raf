#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RafSaveSettings.generated.h"

/**
 *  World save settings, in Project Settings > Game > Raf Save. Saved to Config/DefaultGame.ini.
 */
UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Raf Save"))
class URafSaveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:

	/**
	 *  In levels with a world generator, restored players and drops on the ground wait, held still, until the
	 *  terrain under them has collision, so they don't fall through ground that isn't built yet. After this long
	 *  they're let go anyway.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Loading", meta=(Units="s", ClampMin="0"))
	float GroundWaitTimeout = 15.0f;

	/** How far below a waiting player or drop the ground is looked for */
	UPROPERTY(Config, EditAnywhere, Category="Loading", meta=(Units="cm", ClampMin="50"))
	float GroundCheckDistance = 5000.0f;
};
