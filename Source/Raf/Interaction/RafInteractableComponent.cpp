#include "RafInteractableComponent.h"
#include "RafInteractionLibrary.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

URafInteractableComponent::URafInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// replicates bInteractionEnabled and the state of subclasses
	SetIsReplicatedByDefault(true);

	PromptText = NSLOCTEXT("RafInteraction", "DefaultPrompt", "interact");
}

void URafInteractableComponent::SetInteractionEnabled(bool bEnabled)
{
	// clients get the value through replication
	AActor* const Owner = GetOwner();
	if ((Owner && !Owner->HasAuthority()) || bInteractionEnabled == bEnabled)
	{
		return;
	}

	bInteractionEnabled = bEnabled;

	// sends it now, and wakes a dormant owner, such as a megastructure part, that wouldn't send it otherwise
	if (Owner)
	{
		Owner->ForceNetUpdate();
	}

	WarnIfStateCannotReplicate();
}

void URafInteractableComponent::WarnIfStateCannotReplicate()
{
#if !UE_BUILD_SHIPPING
	const AActor* const Owner = GetOwner();
	if (bWarnedStateCannotReplicate || !Owner || Owner->GetIsReplicated())
	{
		return;
	}

	// only servers have clients that would miss the change
	const ENetMode NetMode = Owner->GetNetMode();
	if (NetMode != NM_ListenServer && NetMode != NM_DedicatedServer)
	{
		return;
	}

	bWarnedStateCannotReplicate = true;
	UE_LOG(LogRaf, Warning, TEXT("Interactable '%s' on '%s': the actor doesn't replicate, so clients won't see this interactable's state change. Turn on Replicates in the actor's Class Defaults."),
		*GetName(), *GetNameSafe(Owner));
#endif
}

bool URafInteractableComponent::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	return bInteractionEnabled;
}

FRafInteractionPrompt URafInteractableComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	FRafInteractionPrompt Prompt;
	Prompt.ActionText = PromptText;
	return Prompt;
}

void URafInteractableComponent::Interact_Implementation(URafInteractorComponent* Interactor)
{
	OnInteracted.Broadcast(Interactor);
}

void URafInteractableComponent::BeginFocus_Implementation(URafInteractorComponent* Interactor)
{
	// with split screen, several local players can look at the same thing
	++LocalFocusCount;

	if (LocalFocusCount == 1 && bHighlightOnFocus)
	{
		URafInteractionLibrary::SetHighlighted(this, true, HighlightStencilValue);
	}
}

void URafInteractableComponent::EndFocus_Implementation(URafInteractorComponent* Interactor)
{
	if (LocalFocusCount == 0)
	{
		return;
	}

	--LocalFocusCount;

	if (LocalFocusCount == 0 && bHighlightOnFocus)
	{
		URafInteractionLibrary::SetHighlighted(this, false, HighlightStencilValue);
	}
}

void URafInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafInteractableComponent, bInteractionEnabled);
}

void URafInteractableComponent::BeginPlay()
{
	Super::BeginPlay();

#if !UE_BUILD_SHIPPING
	// interactables are found by tracing, so something this one covers has to block the trace
	TArray<UPrimitiveComponent*> Covered;
	URafInteractionLibrary::GetCoveredPrimitives(this, Covered);

	const bool bCanBeFocused = Covered.ContainsByPredicate([](const UPrimitiveComponent* Primitive)
	{
		return CollisionEnabledHasQuery(Primitive->GetCollisionEnabled())
			&& Primitive->GetCollisionResponseToChannel(RafTraceChannel_Interaction) == ECR_Block;
	});

	if (!bCanBeFocused)
	{
		UE_LOG(LogRaf, Warning, TEXT("Interactable '%s' on '%s' can't be focused: nothing it covers blocks the Interaction trace channel. Attach it to a mesh or volume that blocks Interaction."),
			*GetName(), *GetNameSafe(GetOwner()));
	}
#endif
}
