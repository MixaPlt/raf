#include "RafCreatureAIController.h"
#include "RafCreature.h"
#include "RafCreatureLeapComponent.h"
#include "Navigation/PathFollowingComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISense_Sight.h"

ARafCreatureAIController::ARafCreatureAIController()
{
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));

	// without teams, players are neutral to it
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;

	SetPerceptionComponent(*CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception")));
	PerceptionComponent->ConfigureSense(*SightConfig);
	PerceptionComponent->SetDominantSense(UAISense_Sight::StaticClass());
}

void ARafCreatureAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (const ARafCreature* const Creature = Cast<ARafCreature>(InPawn))
	{
		SightConfig->SightRadius = Creature->SightRadius;
		SightConfig->LoseSightRadius = FMath::Max(Creature->LoseSightRadius, Creature->SightRadius);
		SightConfig->PeripheralVisionAngleDegrees = Creature->SightAngle;
		PerceptionComponent->ConfigureSense(*SightConfig);
	}
}

void ARafCreatureAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const ARafCreature* const Creature = Cast<ARafCreature>(GetPawn());
	if (!Creature || Creature->GetLeap()->IsBusy())
	{
		// a leap moves the creature until it has recovered
		return;
	}

	APawn* const Seen = FindTarget();
	if (!Seen)
	{
		if (Target.IsValid())
		{
			// lost them: go where it last saw them, and wait there
			Target = nullptr;
			MoveToLocation(LastSeenLocation, -1.0f, true, true, true, false);
		}
		return;
	}

	Target = Seen;
	LastSeenLocation = Seen->GetNavAgentLocation();

	if (Creature->GetLeap()->CanLeapAt(Seen) && LineOfSightTo(Seen))
	{
		StopMovement();
		Creature->GetLeap()->StartLeap(Seen);
	}
	else if (GetMoveStatus() == EPathFollowingStatus::Idle || GetPathFollowingComponent()->GetMoveGoal() != Seen)
	{
		MoveToActor(Seen, -1.0f, true, true, false);
	}
}

APawn* ARafCreatureAIController::FindTarget() const
{
	TArray<AActor*> SeenActors;
	PerceptionComponent->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), SeenActors);

	// keep to the player it chases while it sees them, so it doesn't switch back and forth
	APawn* const Current = Target.Get();
	if (Current && Current->IsPlayerControlled() && SeenActors.Contains(Current))
	{
		return Current;
	}

	APawn* Nearest = nullptr;
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (AActor* const Actor : SeenActors)
	{
		APawn* const Pawn = Cast<APawn>(Actor);
		if (Pawn && Pawn->IsPlayerControlled())
		{
			const double DistanceSquared = FVector::DistSquared(Pawn->GetActorLocation(), GetPawn()->GetActorLocation());
			if (DistanceSquared < NearestDistanceSquared)
			{
				Nearest = Pawn;
				NearestDistanceSquared = DistanceSquared;
			}
		}
	}
	return Nearest;
}
