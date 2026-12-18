#include "RafInteractorComponent.h"
#include "RafInteractionLibrary.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Raf.h"

namespace RafInteractorPrivate
{
	TAutoConsoleVariable<bool> CVarDebugInteraction(
		TEXT("raf.Interaction.Debug"),
		false,
		TEXT("Draws the local player's interaction trace: green while it focuses an interactable, red otherwise."));
}

URafInteractorComponent::URafInteractorComponent()
{
	// only local players track focus, so ticking stays off until one controls the pawn
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	// server RPCs need a replicated component
	SetIsReplicatedByDefault(true);
}

void URafInteractorComponent::BeginPlay()
{
	Super::BeginPlay();

	// the controller can arrive after BeginPlay, especially on clients
	if (APawn* Pawn = GetOwnerPawn())
	{
		Pawn->ReceiveControllerChangedDelegate.AddDynamic(this, &URafInteractorComponent::OnPawnControllerChanged);
	}

	UpdateTickEnabled();
}

void URafInteractorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APawn* Pawn = GetOwnerPawn())
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &URafInteractorComponent::OnPawnControllerChanged);
	}

	SetFocus(nullptr, FRafInteractionPrompt(), false);

	Super::EndPlay(EndPlayReason);
}

void URafInteractorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UpdateFocus();
}

void URafInteractorComponent::Interact(ERafInteractionInput Input)
{
	if (!IsLocalPlayerInteractor())
	{
		return;
	}

	// the prompt already shows whether this works, so don't ask the server otherwise. An interactable takes one input,
	// so Grab doesn't open a door and Interact doesn't grab
	UObject* const Interactable = Focus.Interactable;
	if (!IsValid(Interactable) || !Focus.bCanInteract || Focus.Prompt.Input != Input)
	{
		return;
	}

	// some interactables act on this machine instead, such as a ladder, which the character gets on in its next move
	if (IRafInteractable::Execute_InteractLocally(Interactable, this))
	{
		return;
	}

	ServerInteract(Interactable);
}

void URafInteractorComponent::ServerInteract_Implementation(UObject* Interactable)
{
	InteractWith(Interactable);
}

void URafInteractorComponent::SetFocusOverride(UObject* Interactable)
{
	FocusOverride = Interactable;
}

void URafInteractorComponent::AddIgnoredActor(AActor* Actor)
{
	if (Actor)
	{
		IgnoredActors.AddUnique(Actor);
	}
}

void URafInteractorComponent::RemoveIgnoredActor(AActor* Actor)
{
	// actors that are gone go too
	IgnoredActors.RemoveAll([Actor](const TWeakObjectPtr<AActor>& Ignored) { return !Ignored.IsValid() || Ignored.Get() == Actor; });
}

bool URafInteractorComponent::InteractWith(UObject* Interactable)
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return false;
	}

	// a null target here usually means a client sent an object the server can't look up
	if (!URafInteractionLibrary::IsInteractable(Interactable))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s tried to interact with '%s', which isn't an interactable on the server. Create interactable components in C++ constructors or the Blueprint Components panel, and make spawned interactable actors replicate."),
			*GetNameSafe(Owner), *GetNameSafe(Interactable));
		return false;
	}

	// the client checked reach against its own view, so allow some slack for lag and moving vehicles
	const APawn* const Pawn = GetOwnerPawn();
	const FVector EyeLocation = Pawn ? Pawn->GetPawnViewLocation() : Owner->GetActorLocation();
	const double Distance = URafInteractionLibrary::GetDistanceToInteractable(Interactable, EyeLocation);

	if (Distance > InteractionDistance + ServerDistanceTolerance)
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't interact with %s: it's %.0f cm away"), *GetNameSafe(Owner), *GetNameSafe(Interactable), Distance);
		return false;
	}

	if (!IRafInteractable::Execute_CanInteract(Interactable, this))
	{
		UE_LOG(LogRaf, Log, TEXT("%s can't interact with %s right now"), *GetNameSafe(Owner), *GetNameSafe(Interactable));
		return false;
	}

	IRafInteractable::Execute_Interact(Interactable, this);
	return true;
}

bool URafInteractorComponent::GetTraceStartAndDirection(FVector& OutStart, FVector& OutDirection) const
{
	const APawn* const Pawn = GetOwnerPawn();
	if (!Pawn)
	{
		return false;
	}

	// start at the eyes and aim the way the camera looks
	OutStart = Pawn->GetPawnViewLocation();

	FRotator ViewRotation = Pawn->GetViewRotation();
	if (const APlayerController* PlayerController = Pawn->GetController<APlayerController>())
	{
		FVector CameraLocation;
		PlayerController->GetPlayerViewPoint(CameraLocation, ViewRotation);
	}

	OutDirection = ViewRotation.Vector();
	return true;
}

void URafInteractorComponent::OnPawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	UpdateTickEnabled();
}

APawn* URafInteractorComponent::GetOwnerPawn() const
{
	return Cast<APawn>(GetOwner());
}

bool URafInteractorComponent::IsLocalPlayerInteractor() const
{
	const APawn* const Pawn = GetOwnerPawn();
	const AController* const Controller = Pawn ? Pawn->GetController() : nullptr;
	return Controller && Controller->IsLocalPlayerController();
}

void URafInteractorComponent::UpdateTickEnabled()
{
	const bool bIsLocalPlayer = IsLocalPlayerInteractor();
	SetComponentTickEnabled(bIsLocalPlayer);

	// remote players and AI don't focus anything
	if (!bIsLocalPlayer)
	{
		SetFocus(nullptr, FRafInteractionPrompt(), false);
	}
}

void URafInteractorComponent::UpdateFocus()
{
	UWorld* const World = GetWorld();
	AActor* const Owner = GetOwner();

	FVector Start;
	FVector Direction;
	if (!World || !Owner || !GetTraceStartAndDirection(Start, Direction))
	{
		SetFocus(nullptr, FRafInteractionPrompt(), false);
		return;
	}

	if (UObject* const Override = FocusOverride.Get())
	{
		SetFocus(Override, IRafInteractable::Execute_GetInteractionPrompt(Override, this), IRafInteractable::Execute_CanInteract(Override, this));
		return;
	}

	const FVector End = Start + Direction * InteractionDistance;

	// ignore the pawn, anything attached to it, and the actors it passes through, such as a held item
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RafInteractionTrace), false, Owner);
	TArray<AActor*> AttachedActors;
	Owner->GetAttachedActors(AttachedActors, true, true);
	QueryParams.AddIgnoredActors(AttachedActors);
	for (const TWeakObjectPtr<AActor>& Ignored : IgnoredActors)
	{
		if (const AActor* const Actor = Ignored.Get())
		{
			QueryParams.AddIgnoredActor(Actor);
		}
	}

	FHitResult Hit;
	const bool bHit = TraceRadius > 0.0f
		? World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, TraceChannel, FCollisionShape::MakeSphere(TraceRadius), QueryParams)
		: World->LineTraceSingleByChannel(Hit, Start, End, TraceChannel, QueryParams);

	UObject* NewInteractable = bHit ? URafInteractionLibrary::FindInteractable(Hit.GetComponent()) : nullptr;

	FRafInteractionPrompt NewPrompt;
	bool bNewCanInteract = false;
	if (NewInteractable)
	{
		NewPrompt = IRafInteractable::Execute_GetInteractionPrompt(NewInteractable, this);
		bNewCanInteract = IRafInteractable::Execute_CanInteract(NewInteractable, this);

		// an empty prompt hides the interactable: no prompt, no outline, and Interact does nothing
		if (NewPrompt.ActionText.IsEmpty())
		{
			NewInteractable = nullptr;
			NewPrompt = FRafInteractionPrompt();
			bNewCanInteract = false;
		}
	}

#if ENABLE_DRAW_DEBUG
	if (RafInteractorPrivate::CVarDebugInteraction.GetValueOnGameThread())
	{
		const FColor Color = NewInteractable ? FColor::Green : FColor::Red;
		DrawDebugLine(World, Start, bHit ? Hit.Location : End, Color, false, -1.0f, 0, 1.0f);

		if (bHit)
		{
			DrawDebugPoint(World, Hit.ImpactPoint, 10.0f, Color, false, -1.0f);
		}
	}
#endif

	SetFocus(NewInteractable, NewPrompt, bNewCanInteract);
}

void URafInteractorComponent::SetFocus(UObject* NewInteractable, const FRafInteractionPrompt& NewPrompt, bool bNewCanInteract)
{
	UObject* const OldInteractable = Focus.Interactable;
	const bool bInteractableChanged = OldInteractable != NewInteractable;

	if (!bInteractableChanged && Focus.bCanInteract == bNewCanInteract && Focus.Prompt.IsSameAs(NewPrompt))
	{
		return;
	}

	// a destroyed interactable doesn't need its focus ended
	if (bInteractableChanged && IsValid(OldInteractable))
	{
		IRafInteractable::Execute_EndFocus(OldInteractable, this);
	}

	Focus.Interactable = NewInteractable;
	Focus.Prompt = NewPrompt;
	Focus.bCanInteract = bNewCanInteract;

	if (bInteractableChanged && NewInteractable)
	{
		IRafInteractable::Execute_BeginFocus(NewInteractable, this);
	}

	OnFocusChanged.Broadcast(Focus);
}
