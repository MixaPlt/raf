#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafMegastructureModule.generated.h"

class USceneComponent;

/**
 *  Base class for the modules a modular megastructure is built from (ARafModularMegastructure). Make one Blueprint
 *  per module and put its meshes, its collision and its own Raf Air Volume in it; without one, the module is full of
 *  water.
 *
 *  The megastructure spawns its modules on the server and they replicate, so clients get them in the same places,
 *  with their state.
 */
UCLASS(Abstract)
class ARafMegastructureModule : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafMegastructureModule();

protected:

	/** Movable root, at the module's origin, that its components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;
};
