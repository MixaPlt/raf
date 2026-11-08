#include "RafPartSwitchComponent.h"
#include "RafVehiclePartComponent.h"
#include "GameFramework/Actor.h"
#include "Raf.h"

URafPartSwitchComponent::URafPartSwitchComponent()
{
	PromptWhenOn = NSLOCTEXT("RafVehicleParts", "TurnOff", "turn off");
	PromptWhenOff = NSLOCTEXT("RafVehicleParts", "TurnOn", "turn on");
}

URafVehiclePartComponent* URafPartSwitchComponent::GetPart() const
{
	// the walk stays inside the switch's actor, so a switch in an attachment never reaches the vehicle's own parts
	const AActor* const Owner = GetOwner();
	for (USceneComponent* Component = GetAttachParent(); Component && Component->GetOwner() == Owner; Component = Component->GetAttachParent())
	{
		if (URafVehiclePartComponent* const Part = Cast<URafVehiclePartComponent>(Component))
		{
			return Part;
		}
	}

	return nullptr;
}

bool URafPartSwitchComponent::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	return Super::CanInteract_Implementation(Interactor) && GetPart() != nullptr;
}

FRafInteractionPrompt URafPartSwitchComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	FRafInteractionPrompt Prompt = Super::GetInteractionPrompt_Implementation(Interactor);

	// the part's state replicates, so this reads correctly on the local player's machine
	if (const URafVehiclePartComponent* const Part = GetPart())
	{
		const FText& StatePrompt = Part->IsOn() ? PromptWhenOn : PromptWhenOff;
		if (!StatePrompt.IsEmpty())
		{
			Prompt.ActionText = StatePrompt;
		}
	}

	return Prompt;
}

void URafPartSwitchComponent::Interact_Implementation(URafInteractorComponent* Interactor)
{
	// runs on the server after Interaction checked reach, and changes the part's replicated state
	if (URafVehiclePartComponent* const Part = GetPart())
	{
		Part->SetIsOn(!Part->IsOn());
	}

	Super::Interact_Implementation(Interactor);
}

void URafPartSwitchComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetPart())
	{
		UE_LOG(LogRaf, Warning, TEXT("Part switch '%s' on '%s' has no vehicle part above it, so it can't switch anything. Attach it under the part or one of its meshes."),
			*GetName(), *GetNameSafe(GetOwner()));
	}
}
