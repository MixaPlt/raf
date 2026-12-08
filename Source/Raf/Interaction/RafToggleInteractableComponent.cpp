#include "RafToggleInteractableComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

URafToggleInteractableComponent::URafToggleInteractableComponent()
{
	PromptWhenOn = NSLOCTEXT("RafInteraction", "TurnOff", "turn off");
	PromptWhenOff = NSLOCTEXT("RafInteraction", "TurnOn", "turn on");
}

void URafToggleInteractableComponent::SetIsOn(bool bNewIsOn)
{
	// clients get the state through replication. Actors have authority while they're constructed,
	// so calling this from a constructor sets the starting state
	AActor* const Owner = GetOwner();
	if ((Owner && !Owner->HasAuthority()) || bIsOn == bNewIsOn)
	{
		return;
	}

	bIsOn = bNewIsOn;
	OnToggled.Broadcast(bIsOn);

	// actors like megastructure modules update once a second, so send the change now
	if (Owner)
	{
		Owner->ForceNetUpdate();
	}

	WarnIfStateCannotReplicate();
}

void URafToggleInteractableComponent::BeginPlay()
{
	Super::BeginPlay();

	// the state is the point of this component, so flag a non-replicated actor before anyone toggles it
	WarnIfStateCannotReplicate();
}

FRafInteractionPrompt URafToggleInteractableComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	FRafInteractionPrompt Prompt = Super::GetInteractionPrompt_Implementation(Interactor);

	const FText& StatePrompt = bIsOn ? PromptWhenOn : PromptWhenOff;
	if (!StatePrompt.IsEmpty())
	{
		Prompt.ActionText = StatePrompt;
	}

	return Prompt;
}

void URafToggleInteractableComponent::Interact_Implementation(URafInteractorComponent* Interactor)
{
	SetIsOn(!bIsOn);

	Super::Interact_Implementation(Interactor);
}

void URafToggleInteractableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafToggleInteractableComponent, bIsOn);
}

void URafToggleInteractableComponent::OnRep_IsOn()
{
	OnToggled.Broadcast(bIsOn);
}

void URafToggleInteractableComponent::OnRafLoaded_Implementation()
{
	OnToggled.Broadcast(bIsOn);
}
