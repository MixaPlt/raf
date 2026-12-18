#include "RafGrabberComponent.h"
#include "RafGrabbableComponent.h"
#include "RafInteractorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Raf.h"

namespace RafGrabberPrivate
{
	TAutoConsoleVariable<bool> CVarDebugGrabbing(
		TEXT("raf.Grabbing.Debug"),
		false,
		TEXT("Draws each held item's pull to its hold point on the machines that pull it, the server and the holder's: green under Hold Force, yellow at it."));

	/** Unreal's physics works in kg*cm/s^2 and kg*cm/s; the grabber works in newtons and newton-seconds */
	constexpr double NewtonsToUnrealForce = 100.0;
}

URafGrabberComponent::URafGrabberComponent()
{
	// pulls before the physics step, and only while the pawn holds something on a machine that pulls
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	// server RPCs need a replicated component
	SetIsReplicatedByDefault(true);
}

FVector URafGrabberComponent::GetHoldPoint() const
{
	const APawn* const Pawn = GetOwnerPawn();
	if (!Pawn)
	{
		return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
	}

	// the interaction trace's line. The server has a remote player's view from each of its moves
	return Pawn->GetPawnViewLocation() + Pawn->GetViewRotation().Vector() * HoldDistance;
}

void URafGrabberComponent::Release()
{
	URafGrabbableComponent* const Item = HeldItem.Get();
	if (!Item || !IsLocalPlayerGrabber())
	{
		return;
	}

	// a client lets go of its own copy at once; the server lets go of its copy when this arrives
	if (!GetOwner()->HasAuthority())
	{
		StopHolding(Item);
	}

	ServerRelease();
}

void URafGrabberComponent::Throw()
{
	URafGrabbableComponent* const Item = HeldItem.Get();
	const APawn* const Pawn = GetOwnerPawn();
	if (!Item || !Pawn || !IsLocalPlayerGrabber())
	{
		return;
	}

	const FVector Direction = Pawn->GetViewRotation().Vector();

	// a client throws its own copy at once; the server throws its copy when this arrives
	if (!GetOwner()->HasAuthority())
	{
		StopHolding(Item);
		AddThrowImpulse(*Item, Direction);
	}

	ServerThrow(Direction);
}

void URafGrabberComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	URafGrabbableComponent* const Item = HeldItem.Get();
	UPrimitiveComponent* const Body = Item ? Item->GetBody() : nullptr;
	const APawn* const Pawn = GetOwnerPawn();
	UWorld* const World = GetWorld();
	if (!Body || !Pawn || !World || !Body->IsSimulatingPhysics() || DeltaTime <= 0.0f)
	{
		return;
	}

	const FVector HoldPoint = GetHoldPoint();
	const FVector Center = Body->GetCenterOfMass();

	// the server lets go of an item stuck far from the hold point, of one the pawn stands on, which would carry the pawn
	// as it's pulled, and when nobody controls the pawn any more
	if (GetOwner()->HasAuthority())
	{
		const double Distance = FVector::Dist(Center, HoldPoint);
		FString Reason;
		if (!Pawn->GetController())
		{
			Reason = TEXT("nobody controls the pawn");
		}
		else if (Pawn->GetMovementBase() == Body)
		{
			Reason = TEXT("the pawn stands on it");
		}
		else if (Distance > BreakDistance)
		{
			Reason = FString::Printf(TEXT("it's %.0f cm from the hold point"), Distance);
		}

		if (!Reason.IsEmpty())
		{
			UE_LOG(LogRaf, Log, TEXT("%s can't hold %s any more: %s"), *Pawn->GetName(), *GetNameSafe(Item->GetOwner()), *Reason);
			Item->SetHolder(nullptr);
			return;
		}
	}

	// a critically damped velocity servo: the item heads for the hold point while moving with it. Its weight is part of
	// the pull, so a heavy item drags instead of lifting
	const FVector HoldVelocity = bHasLastHoldPoint ? (HoldPoint - LastHoldPoint) / DeltaTime : Pawn->GetVelocity();
	LastHoldPoint = HoldPoint;
	bHasLastHoldPoint = true;

	const double Frequency = 1.0 / HoldResponseTime;
	const FVector WantedVelocity = HoldVelocity + (HoldPoint - Center) * (0.5 * Frequency);
	const FVector Acceleration = (WantedVelocity - Body->GetPhysicsLinearVelocity()) * (2.0 * Frequency);
	const FVector Gravity(0.0, 0.0, World->GetGravityZ());
	const FVector WantedForce = (Acceleration - Gravity) * Body->GetMass();
	const double MaxForce = HoldForce * RafGrabberPrivate::NewtonsToUnrealForce;
	Body->AddForce(WantedForce.GetClampedToMaxSize(MaxForce));

#if ENABLE_DRAW_DEBUG
	if (RafGrabberPrivate::CVarDebugGrabbing.GetValueOnGameThread())
	{
		const FColor Color = WantedForce.SizeSquared() > FMath::Square(MaxForce) ? FColor::Yellow : FColor::Green;
		DrawDebugLine(World, Center, HoldPoint, Color, false, -1.0f, 0, 1.0f);
		DrawDebugPoint(World, HoldPoint, 10.0f, Color, false, -1.0f);
	}
#endif
}

void URafGrabberComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const APawn* const Pawn = GetOwnerPawn())
	{
		if (UPawnMovementComponent* const Movement = Pawn->GetMovementComponent())
		{
			AddTickPrerequisiteComponent(Movement);
		}
	}
}

void URafGrabberComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URafGrabbableComponent* const Item = HeldItem.Get())
	{
		if (GetOwner()->HasAuthority())
		{
			Item->SetHolder(nullptr);
		}
		else
		{
			StopHolding(Item);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void URafGrabberComponent::ServerRelease_Implementation()
{
	URafGrabbableComponent* const Item = HeldItem.Get();
	if (!Item)
	{
		UE_LOG(LogRaf, Log, TEXT("%s has nothing to let go of"), *GetNameSafe(GetOwner()));
		return;
	}

	Item->SetHolder(nullptr);
}

void URafGrabberComponent::ServerThrow_Implementation(FVector_NetQuantizeNormal Direction)
{
	URafGrabbableComponent* const Item = HeldItem.Get();
	if (!Item)
	{
		UE_LOG(LogRaf, Log, TEXT("%s has nothing to throw"), *GetNameSafe(GetOwner()));
		return;
	}

	Item->SetHolder(nullptr);
	AddThrowImpulse(*Item, Direction.GetSafeNormal());
}

void URafGrabberComponent::StartHolding(URafGrabbableComponent* Item)
{
	if (!Item || HeldItem.Get() == Item)
	{
		return;
	}

	if (URafGrabbableComponent* const OldItem = HeldItem.Get())
	{
		StopHolding(OldItem);
	}

	HeldItem = Item;
	bHasLastHoldPoint = false;
	UPrimitiveComponent* const Body = Item->GetBody();

	// the holder carries the item's weight, so a held item can't lift its holder, as it can't lift anyone else
	const APawn* const Pawn = GetOwnerPawn();
	if (UCharacterMovementComponent* const Movement = Pawn ? Cast<UCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr)
	{
		AddedMass = Body ? Body->GetMass() : 0.0f;
		Movement->Mass += AddedMass;
	}

	if (Body)
	{
		ItemAngularDamping = Body->GetAngularDamping();
		Body->SetAngularDamping(HeldAngularDamping);
	}

	// the local player's interaction trace passes through what it holds, so Interact reaches what's behind it
	if (IsLocalPlayerGrabber())
	{
		if (URafInteractorComponent* const Interactor = GetOwner()->FindComponentByClass<URafInteractorComponent>())
		{
			Interactor->AddIgnoredActor(Item->GetOwner());
		}
	}

	// the server and the holder's machine pull their own copies; other machines follow the server's
	SetComponentTickEnabled(GetOwner()->HasAuthority() || IsLocalPlayerGrabber());
}

void URafGrabberComponent::StopHolding(URafGrabbableComponent* Item)
{
	if (!Item || HeldItem.Get() != Item)
	{
		return;
	}

	HeldItem.Reset();
	SetComponentTickEnabled(false);

	const APawn* const Pawn = GetOwnerPawn();
	if (UCharacterMovementComponent* const Movement = Pawn ? Cast<UCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr)
	{
		Movement->Mass -= AddedMass;
	}
	AddedMass = 0.0f;

	if (UPrimitiveComponent* const Body = Item->GetBody())
	{
		Body->SetAngularDamping(ItemAngularDamping);
	}

	if (URafInteractorComponent* const Interactor = GetOwner()->FindComponentByClass<URafInteractorComponent>())
	{
		Interactor->RemoveIgnoredActor(Item->GetOwner());
	}
}

void URafGrabberComponent::AddThrowImpulse(const URafGrabbableComponent& Item, const FVector& Direction) const
{
	UPrimitiveComponent* const Body = Item.GetBody();
	if (Body && Body->IsSimulatingPhysics())
	{
		Body->AddImpulse(Direction * (ThrowImpulse * RafGrabberPrivate::NewtonsToUnrealForce));
	}
}

APawn* URafGrabberComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

bool URafGrabberComponent::IsLocalPlayerGrabber() const
{
	const APawn* const Pawn = GetOwnerPawn();
	const AController* const Controller = Pawn ? Pawn->GetController() : nullptr;
	return Controller && Controller->IsLocalPlayerController();
}
