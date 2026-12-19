#include "RafCreatureLeapComponent.h"
#include "Raf.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace RafCreatureLeapPrivate
{
	/** Seconds an arc from StartZ takes to rise ArcHeight above the higher end (X) and fall from there to EndZ (Y) */
	FVector2D ArcTimes(double StartZ, double EndZ, double ArcHeight, double Gravity)
	{
		const double Apex = FMath::Max(StartZ, EndZ) + ArcHeight;
		return FVector2D(FMath::Sqrt(2.0 * (Apex - StartZ) / Gravity), FMath::Sqrt(2.0 * (Apex - EndZ) / Gravity));
	}
}

URafCreatureLeapComponent::URafCreatureLeapComponent()
{
	// ticks only during a leap
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URafCreatureLeapComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<ACharacter>(GetOwner());
	if (Character)
	{
		Character->LandedDelegate.AddDynamic(this, &URafCreatureLeapComponent::HandleLanded);
	}
}

bool URafCreatureLeapComponent::CanLeapAt(const AActor* Target) const
{
	return Target && Character && Phase == ERafLeapPhase::Ready
		&& GetWorld()->GetTimeSeconds() >= ReadyTime
		&& Character->GetCharacterMovement()->IsMovingOnGround()
		&& FVector::Dist(Character->GetActorLocation(), Target->GetActorLocation()) <= Range;
}

void URafCreatureLeapComponent::StartLeap(AActor* Target)
{
	if (CanLeapAt(Target))
	{
		LeapTarget = Target;
		Phase = ERafLeapPhase::WindingUp;
		PhaseTimeLeft = WindupTime;
		SetComponentTickEnabled(true);
	}
}

void URafCreatureLeapComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	switch (Phase)
	{
	case ERafLeapPhase::WindingUp:
		if (const AActor* const Target = LeapTarget.Get())
		{
			const FRotator Facing(0.0f, (Target->GetActorLocation() - Character->GetActorLocation()).Rotation().Yaw, 0.0f);
			Character->SetActorRotation(FMath::RInterpConstantTo(Character->GetActorRotation(), Facing, DeltaTime, TurnRate));
		}
		PhaseTimeLeft -= DeltaTime;
		if (PhaseTimeLeft <= 0.0f)
		{
			Launch();
		}
		break;

	case ERafLeapPhase::Airborne:
		if (!bHasHit)
		{
			CheckHit();
		}
		break;

	case ERafLeapPhase::Recovering:
		PhaseTimeLeft -= DeltaTime;
		if (PhaseTimeLeft <= 0.0f)
		{
			Finish();
		}
		break;

	default:
		break;
	}
}

void URafCreatureLeapComponent::Launch()
{
	const AActor* const Target = LeapTarget.Get();
	UCharacterMovementComponent* const Movement = Character->GetCharacterMovement();
	const double Gravity = -Movement->GetGravityZ();
	if (!Target || !Movement->IsMovingOnGround() || Gravity <= 0.0)
	{
		// the player is gone, or something knocked it off its feet
		Finish();
		return;
	}

	// aim ahead of the player for part of the flight, but no farther across than Range
	const FVector Start = Character->GetActorLocation();
	FVector Aim = Target->GetActorLocation();
	const FVector2D GuessTimes = RafCreatureLeapPrivate::ArcTimes(Start.Z, Aim.Z, ArcHeight, Gravity);
	Aim += Target->GetVelocity() * ((GuessTimes.X + GuessTimes.Y) * Lead);
	const FVector Across = FVector(Aim.X - Start.X, Aim.Y - Start.Y, 0.0).GetClampedToMaxSize(Range);

	const FVector2D Times = RafCreatureLeapPrivate::ArcTimes(Start.Z, Aim.Z, ArcHeight, Gravity);
	const FVector Velocity = Across / (Times.X + Times.Y) + FVector(0.0, 0.0, Gravity * Times.X);

	if (!Across.IsNearlyZero())
	{
		Character->SetActorRotation(FRotator(0.0f, Across.Rotation().Yaw, 0.0f));
	}
	Character->LaunchCharacter(Velocity, true, true);
	Phase = ERafLeapPhase::Airborne;
	bHasHit = false;
}

void URafCreatureLeapComponent::CheckHit()
{
	const UCapsuleComponent* const Capsule = Character->GetCapsuleComponent();
	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(RafCreatureLeap), false, Character);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Capsule->GetComponentLocation(), Capsule->GetComponentQuat(),
		FCollisionObjectQueryParams(ECC_Pawn), Capsule->GetCollisionShape(HitReach), Params);

	for (const FOverlapResult& Overlap : Overlaps)
	{
		APawn* const Player = Cast<APawn>(Overlap.GetActor());
		if (Player && Player->IsPlayerControlled())
		{
			bHasHit = true;
			UE_LOG(LogRaf, Log, TEXT("%s %s's leap hit %s"), RafMachineTag(GetWorld()), *GetOwner()->GetName(), *Player->GetName());
			OnLeapHit.Broadcast(Player);
			return;
		}
	}
}

void URafCreatureLeapComponent::Finish()
{
	Phase = ERafLeapPhase::Ready;
	ReadyTime = GetWorld()->GetTimeSeconds() + Cooldown;
	LeapTarget = nullptr;
	SetComponentTickEnabled(false);
}

void URafCreatureLeapComponent::HandleLanded(const FHitResult& Hit)
{
	if (Phase == ERafLeapPhase::Airborne)
	{
		// it lands where it comes down, without sliding on
		Character->GetCharacterMovement()->StopMovementImmediately();
		Phase = ERafLeapPhase::Recovering;
		PhaseTimeLeft = RecoverTime;
	}
}
