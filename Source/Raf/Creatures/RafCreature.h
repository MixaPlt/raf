#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RafCreature.generated.h"

class URafCreatureLeapComponent;

/**
 *  A creature: a character that ARafCreatureAIController moves on the server, replicated to every machine through its
 *  movement. The controller possesses it when it spawns or begins play and reads its senses from here. A Blueprint
 *  subclass sets the mesh, its anim blueprint, the capsule and the movement's speeds.
 */
UCLASS(abstract)
class ARafCreature : public ACharacter
{
	GENERATED_BODY()

	/** Leaps at a player the controller sends it after */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafCreatureLeapComponent> Leap;

public:

	/** How far it sees players */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Senses", meta=(ClampMin="0", Units="cm"))
	float SightRadius = 1500.0f;

	/** How far a player it sees must get before it loses them. Below SightRadius counts as SightRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Senses", meta=(ClampMin="0", Units="cm"))
	float LoseSightRadius = 2000.0f;

	/** How far to each side of straight ahead it sees: 90 sees the half in front, 180 all around */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Senses", meta=(ClampMin="0", ClampMax="180", Units="Degrees"))
	float SightAngle = 90.0f;

	/** Constructor */
	ARafCreature();

	/** Returns its leap */
	URafCreatureLeapComponent* GetLeap() const { return Leap; }
};
