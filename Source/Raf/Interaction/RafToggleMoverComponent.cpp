#include "RafToggleMoverComponent.h"
#include "Raf.h"
#include "RafToggleInteractableComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

URafToggleMoverComponent::URafToggleMoverComponent()
{
	// ticks only while the parts move
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void URafToggleMoverComponent::BeginPlay()
{
	Super::BeginPlay();

	BeginPlayFrame = GFrameCounter;

	const AActor* const Owner = GetOwner();
	Toggle = FindToggle();
	if (!Toggle)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s Toggle mover '%s' on '%s' finds no toggle to follow, so it moves nothing. Add a Raf Toggle Interactable, or set Toggle Name to one."),
			RafMachineTag(GetWorld()), *GetName(), *GetNameSafe(Owner));
		return;
	}

	const TInlineComponentArray<URafToggleInteractableComponent*> Toggles(Owner);
	if (ToggleName.IsNone() && Toggles.Num() > 1)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s Toggle mover '%s' on '%s' follows '%s', one of %d toggles. Set its Toggle Name."),
			RafMachineTag(GetWorld()), *GetName(), *GetNameSafe(Owner), *Toggle->GetName(), Toggles.Num());
	}

	const TInlineComponentArray<USceneComponent*> Components(Owner);
	for (const FRafToggleMoverPart& Part : Parts)
	{
		if (!Components.ContainsByPredicate([&Part](const USceneComponent* Each) { return Each->GetFName() == Part.Component; }))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s Toggle mover '%s' on '%s' has no component '%s' to move."),
				RafMachineTag(GetWorld()), *GetName(), *GetNameSafe(Owner), *Part.Component.ToString());
		}
	}

	// the state replicates through the toggle, so every machine moves its own copy of the parts
	Toggle->OnToggled.AddDynamic(this, &URafToggleMoverComponent::HandleToggled);
	SnapToState();
}

void URafToggleMoverComponent::SnapToState()
{
	// before BeginPlay, from OnConstruction, it hasn't looked for the toggle yet
	const URafToggleInteractableComponent* const State = Toggle ? Toggle.Get() : FindToggle();
	Progress = (State && State->IsOn()) ? 1.0f : 0.0f;
	MoveParts();
	SetComponentTickEnabled(false);
}

void URafToggleMoverComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// from wherever the parts are, so a change while moving turns them back
	const float Target = (Toggle && Toggle->IsOn()) ? 1.0f : 0.0f;
	const float Step = MoveTime > 0.0f ? DeltaTime / MoveTime : 1.0f;
	Progress = Target > Progress ? FMath::Min(Progress + Step, Target) : FMath::Max(Progress - Step, Target);
	MoveParts();

	if (Progress == Target)
	{
		SetComponentTickEnabled(false);
	}
}

URafToggleInteractableComponent* URafToggleMoverComponent::FindToggle() const
{
	const TInlineComponentArray<URafToggleInteractableComponent*> Toggles(GetOwner());
	for (URafToggleInteractableComponent* const Each : Toggles)
	{
		if (ToggleName.IsNone() || Each->GetFName() == ToggleName)
		{
			return Each;
		}
	}
	return nullptr;
}

void URafToggleMoverComponent::MoveParts()
{
	// gentle at both ends, like a heavy door (the user's call)
	const float Alpha = FMath::SmoothStep(0.0f, 1.0f, Progress);

	const TInlineComponentArray<USceneComponent*> Components(GetOwner());
	for (const FRafToggleMoverPart& Part : Parts)
	{
		USceneComponent* const* const Found = Components.FindByPredicate([&Part](const USceneComponent* Each) { return Each->GetFName() == Part.Component; });
		if (Found)
		{
			(*Found)->SetRelativeLocationAndRotation(FMath::Lerp(Part.ClosedLocation, Part.OpenLocation, Alpha),
				FMath::LerpRange(Part.ClosedRotation, Part.OpenRotation, Alpha));
		}
	}
}

void URafToggleMoverComponent::HandleToggled(bool bIsOn)
{
	// A state set in the frame it began play is where it starts: the actor's own BeginPlay sets it then, and a load
	// restores state right after the actor begins play. Clients get the state before BeginPlay.
	if (MoveTime <= 0.0f || GFrameCounter == BeginPlayFrame)
	{
		SnapToState();
		return;
	}

	SetComponentTickEnabled(true);
}
