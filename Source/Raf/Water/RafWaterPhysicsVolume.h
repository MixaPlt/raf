#pragma once

#include "CoreMinimal.h"
#include "GameFramework/DefaultPhysicsVolume.h"
#include "RafWaterPhysicsVolume.generated.h"

/**
 *  The physics volume a character in water reports to the engine's movement: Water Volume on, and no shape, so the
 *  engine never tracks it. URafWaterSubsystem spawns one on each machine, so it stays concrete.
 */
UCLASS(NotPlaceable, Transient)
class ARafWaterPhysicsVolume : public ADefaultPhysicsVolume
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafWaterPhysicsVolume();
};
