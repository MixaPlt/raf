#include "RafGrabbableComponent.h"
#include "RafGrabberComponent.h"
#include "RafInteractorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

URafGrabbableComponent::URafGrabbableComponent()
{
	PromptText = NSLOCTEXT("RafGrabbing", "DefaultPrompt", "grab");
}

UPrimitiveComponent* URafGrabbableComponent::GetBody() const
{
	return Cast<UPrimitiveComponent>(GetAttachParent());
}

void URafGrabbableComponent::SetHolder(APawn* NewHolder)
{
	AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || Holder == NewHolder)
	{
		return;
	}

	APawn* const OldHolder = Holder;
	Holder = NewHolder;

	// the holder's machine simulates its own copy: as the actor's autonomous proxy, its body takes no physics state from
	// the server. Every other connection gets a simulated proxy, which follows the server's copy
	if (NewHolder)
	{
		if (!OldHolder)
		{
			OwnerBeforeHold = Owner->GetOwner();
		}
		Owner->SetOwner(NewHolder);
		Owner->SetAutonomousProxy(true);
		UE_LOG(LogRaf, Log, TEXT("%s grabbed %s"), *NewHolder->GetName(), *Owner->GetName());
	}
	else
	{
		Owner->SetOwner(OwnerBeforeHold.Get());
		Owner->SetAutonomousProxy(false);
		UE_LOG(LogRaf, Log, TEXT("%s let go of %s"), *GetNameSafe(OldHolder), *Owner->GetName());
	}

	Owner->ForceNetUpdate();

	// the server reacts here as clients do in OnRep_Holder
	HolderChanged(OldHolder);
}

bool URafGrabbableComponent::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	if (Holder || !Super::CanInteract_Implementation(Interactor))
	{
		return false;
	}

	// nobody grabs what a character stands on: a held item is nobody's floor
	const UPrimitiveComponent* const Body = GetBody();
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (It->GetMovementBase() == Body)
		{
			return false;
		}
	}

	// a pawn needs a grabber, and holds one item at a time
	const AActor* const Pawn = Interactor ? Interactor->GetOwner() : nullptr;
	const URafGrabberComponent* const Grabber = Pawn ? Pawn->FindComponentByClass<URafGrabberComponent>() : nullptr;
	return Grabber && !Grabber->GetHeldItem();
}

FRafInteractionPrompt URafGrabbableComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	// nobody gets a prompt while someone holds it
	if (Holder)
	{
		return FRafInteractionPrompt();
	}

	FRafInteractionPrompt Prompt = Super::GetInteractionPrompt_Implementation(Interactor);
	Prompt.Input = ERafInteractionInput::Grab;
	return Prompt;
}

void URafGrabbableComponent::Interact_Implementation(URafInteractorComponent* Interactor)
{
	if (!CanInteract_Implementation(Interactor))
	{
		return;
	}

	SetHolder(Cast<APawn>(Interactor->GetOwner()));

	Super::Interact_Implementation(Interactor);
}

void URafGrabbableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafGrabbableComponent, Holder);
}

void URafGrabbableComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UPrimitiveComponent* const Body = GetBody())
	{
		Body->bReplicatePhysicsToAutonomousProxy = false;
	}
	else
	{
		UE_LOG(LogRaf, Warning, TEXT("Grabbable '%s' on '%s' isn't attached to a primitive, so nothing can be held. Attach it to a mesh that simulates physics."),
			*GetName(), *GetNameSafe(GetOwner()));
	}

	// a late joiner's holder can arrive before play begins
	if (Holder)
	{
		HolderChanged(nullptr);
	}
}

void URafGrabbableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URafGrabberComponent* const Grabber = Holder ? Holder->FindComponentByClass<URafGrabberComponent>() : nullptr)
	{
		Grabber->StopHolding(this);
	}

	Super::EndPlay(EndPlayReason);
}

void URafGrabbableComponent::OnRep_Holder(APawn* OldHolder)
{
	HolderChanged(OldHolder);
}

void URafGrabbableComponent::HolderChanged(APawn* OldHolder)
{
	if (URafGrabberComponent* const OldGrabber = OldHolder ? OldHolder->FindComponentByClass<URafGrabberComponent>() : nullptr)
	{
		OldGrabber->StopHolding(this);
	}

	if (URafGrabberComponent* const NewGrabber = Holder ? Holder->FindComponentByClass<URafGrabberComponent>() : nullptr)
	{
		NewGrabber->StartHolding(this);
	}
}
