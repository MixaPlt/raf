#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RafCreatureAIController.generated.h"

class UAISenseConfig_Sight;

/**
 *  A creature's brain, which exists only on the server. It sees players with AI Perception's sight, set from its
 *  ARafCreature's senses, and goes after one: the player it chases while it still sees them, else the nearest it sees.
 *  It follows them along the navmesh and leaps at them once its leap can reach them over a clear line. When it loses
 *  them, it goes where it last saw them and waits there.
 */
UCLASS()
class ARafCreatureAIController : public AAIController
{
	GENERATED_BODY()

	/** Its sight, set from the creature's senses when it possesses one */
	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

public:

	/** Constructor */
	ARafCreatureAIController();

	/** Picks the player to go after, then leaps at them or follows them */
	virtual void Tick(float DeltaSeconds) override;

protected:

	/** Sets its sight from the creature's senses */
	virtual void OnPossess(APawn* InPawn) override;

private:

	/** Returns the player to go after: the one it chases while it still sees them, else the nearest it sees, or null */
	APawn* FindTarget() const;

	/** The player it chases */
	TWeakObjectPtr<APawn> Target;

	/** Where it last saw them, at their feet */
	FVector LastSeenLocation = FVector::ZeroVector;
};
