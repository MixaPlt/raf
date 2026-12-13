#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafOutpostPart.generated.h"

class USceneComponent;

/**
 *  Base class for what an outpost (ARafOutpost) spawns on its grid: its modules and inserts.
 *  The server spawns each on a mount of its own, owned by the outpost, and it replicates wherever the
 *  outpost is relevant.
 *
 *  It's dormant: it replicates once to each client, late joiners included, and then only after Force Net Update. Raf's
 *  toggles, interactables and inventories call that when they change, so only a Blueprint's own replicated variables
 *  need it after.
 */
UCLASS(Abstract)
class ARafOutpostPart : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafOutpostPart();

protected:

	/** Static root, at the part's place on the grid, that its components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;
};
