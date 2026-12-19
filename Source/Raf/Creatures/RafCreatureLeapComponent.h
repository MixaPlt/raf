#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafCreatureLeapComponent.generated.h"

class ACharacter;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafLeapHitSignature, APawn*, Player);

/** Where a leap is */
enum class ERafLeapPhase : uint8
{
	Ready,
	WindingUp,
	Airborne,
	Recovering
};

/**
 *  Leaps its character at a player: it stops and turns to them for WindupTime, the tell players can dodge, jumps in an
 *  arc toward where they're going, hits the first player it touches in the air, and stays still a moment after landing.
 *  It runs on the server, which moves the character; clients see the leap through its replicated movement. A hit is
 *  only reported for now: logged and broadcast in OnLeapHit.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafCreatureLeapComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** How far it leaps from, center to center */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="cm"))
	float Range = 300.0f;

	/** How far the arc rises above the higher of its start and its aim */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="1", Units="cm"))
	float ArcHeight = 40.0f;

	/** How far it aims ahead of a moving player: 0 where they are, 1 where they'll be when it lands if they keep going */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", ClampMax="1"))
	float Lead = 0.5f;

	/** How long it stops and turns to the player before it leaps: the tell players can dodge */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="s"))
	float WindupTime = 0.4f;

	/** How fast it turns to the player while winding up */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="DegreesPerSecond"))
	float TurnRate = 540.0f;

	/** How far past its capsule a player counts as hit */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="cm"))
	float HitReach = 10.0f;

	/** How long it stays still after landing */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="s"))
	float RecoverTime = 0.6f;

	/** The least time between leaps, counted after recovering */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Leap", meta=(ClampMin="0", Units="s"))
	float Cooldown = 2.0f;

	/** Broadcast on the server when a leap hits a player */
	UPROPERTY(BlueprintAssignable, Category="Leap")
	FRafLeapHitSignature OnLeapHit;

	/** Constructor */
	URafCreatureLeapComponent();

	/** Whether it can leap at Target now: on the ground, rested and within Range */
	bool CanLeapAt(const AActor* Target) const;

	/** Starts a leap at Target if it can, on the server */
	void StartLeap(AActor* Target);

	/** Whether a leap is under way, from the windup to the end of recovering */
	bool IsBusy() const { return Phase != ERafLeapPhase::Ready; }

	/** Winds up, checks for hits in the air, and recovers */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:

	/** Listens for its character's landings */
	virtual void BeginPlay() override;

private:

	/** Jumps toward the target */
	void Launch();

	/** Reports the first player it touches */
	void CheckHit();

	/** Ends the leap and starts the cooldown */
	void Finish();

	/** Starts recovering when it lands from a leap */
	UFUNCTION()
	void HandleLanded(const FHitResult& Hit);

	/** Its character, found at BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<ACharacter> Character;

	/** What it leaps at */
	TWeakObjectPtr<AActor> LeapTarget;

	ERafLeapPhase Phase = ERafLeapPhase::Ready;

	/** Seconds left of winding up or recovering */
	float PhaseTimeLeft = 0.0f;

	/** Whether this leap has hit a player */
	bool bHasHit = false;

	/** World time from which it can leap again */
	double ReadyTime = 0.0;
};
