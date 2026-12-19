#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RafCreatureSpawnComponent.generated.h"

class ARafCreature;

/**
 *  Where a creature starts: when its actor begins play, such as an outpost module, the server spawns one of
 *  CreatureClass standing here, facing the component's forward. Creatures aren't saved, so a loaded world gets a new one.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafCreatureSpawnComponent : public USceneComponent
{
	GENERATED_BODY()

public:

	/** The creature to spawn, such as BP_InfectionForm */
	UPROPERTY(EditAnywhere, Category="Creature")
	TSubclassOf<ARafCreature> CreatureClass;

	/** Constructor */
	URafCreatureSpawnComponent();

protected:

	/** Spawns the creature, on the server */
	virtual void BeginPlay() override;
};
