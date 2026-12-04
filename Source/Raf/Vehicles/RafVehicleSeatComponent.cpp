#include "RafVehicleSeatComponent.h"
#include "RafCharacterMovementComponent.h"
#include "RafInteractorComponent.h"
#include "RafVehicleSeatUserComponent.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

const FName URafVehicleSeatComponent::OutputForward(TEXT("Forward"));
const FName URafVehicleSeatComponent::OutputRight(TEXT("Right"));
const FName URafVehicleSeatComponent::OutputUp(TEXT("Up"));

URafVehicleSeatComponent::URafVehicleSeatComponent()
{
	PromptText = NSLOCTEXT("RafVehicles", "TakeSeat", "take the seat");
	PromptWhenSeated = NSLOCTEXT("RafVehicles", "StandUp", "stand up");
}

FVector URafVehicleSeatComponent::GetSeatLocation(float CapsuleHalfHeight) const
{
	return GetComponentLocation() + GetUpVector() * CapsuleHalfHeight;
}

FVector URafVehicleSeatComponent::GetExitLocation(float CapsuleHalfHeight) const
{
	// the offset is in centimeters whatever the seat's parent is scaled by
	return GetComponentLocation() + GetComponentQuat().RotateVector(ExitOffset) + GetUpVector() * CapsuleHalfHeight;
}

bool URafVehicleSeatComponent::GetPoseTarget(FName Target, FTransform& OutTransform) const
{
	const USceneComponent* const Child = FindPoseTarget(Target);
	if (!Child)
	{
		return false;
	}

	OutTransform = Child->GetComponentTransform();
	return true;
}

bool URafVehicleSeatComponent::PoseTargetHasTag(FName Target, FName Tag) const
{
	const USceneComponent* const Child = FindPoseTarget(Target);
	return Child && Child->ComponentHasTag(Tag);
}

const USceneComponent* URafVehicleSeatComponent::FindPoseTarget(FName Target) const
{
	for (const USceneComponent* const Child : GetAttachChildren())
	{
		if (Child && Child->ComponentHasTag(Target))
		{
			return Child;
		}
	}
	return nullptr;
}

void URafVehicleSeatComponent::SetOccupant(ACharacter* NewOccupant)
{
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || Occupant == NewOccupant)
	{
		return;
	}

	UE_LOG(LogRaf, Log, TEXT("Seat %s on %s: %s"), *GetName(), *GetNameSafe(Owner),
		NewOccupant ? *FString::Printf(TEXT("%s sat down"), *NewOccupant->GetName()) : *FString::Printf(TEXT("%s stood up"), *GetNameSafe(Occupant)));

	Occupant = NewOccupant;

	// nobody steers until the new occupant's input arrives
	Input = FVector::ZeroVector;
	WarnIfStateCannotReplicate();
}

void URafVehicleSeatComponent::SetInput(const FVector& NewInput)
{
	Input = Occupant ? NewInput.BoundToBox(FVector(-1.0), FVector(1.0)) : FVector::ZeroVector;
}

bool URafVehicleSeatComponent::CanInteract_Implementation(URafInteractorComponent* Interactor) const
{
	const ACharacter* const Character = Interactor ? Cast<ACharacter>(Interactor->GetOwner()) : nullptr;
	if (!Character || !Super::CanInteract_Implementation(Interactor))
	{
		return false;
	}

	// the occupant stands up. Anyone else needs a free seat, and to be on foot, falling or swimming, as for a ladder
	if (Occupant)
	{
		return Occupant == Character;
	}

	const URafCharacterMovementComponent* const Movement = Cast<URafCharacterMovementComponent>(Character->GetCharacterMovement());
	const URafVehicleSeatUserComponent* const SeatUser = Character->FindComponentByClass<URafVehicleSeatUserComponent>();
	return Movement && SeatUser && !SeatUser->GetSeat() && Movement->CanStartClimbing();
}

FRafInteractionPrompt URafVehicleSeatComponent::GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const
{
	FRafInteractionPrompt Prompt = Super::GetInteractionPrompt_Implementation(Interactor);

	if (Occupant && Interactor && Occupant == Interactor->GetOwner() && !PromptWhenSeated.IsEmpty())
	{
		Prompt.ActionText = PromptWhenSeated;
	}
	return Prompt;
}

void URafVehicleSeatComponent::Interact_Implementation(URafInteractorComponent* Interactor)
{
	// runs on the server after Interaction checked reach and CanInteract
	ACharacter* const Character = Interactor ? Cast<ACharacter>(Interactor->GetOwner()) : nullptr;
	URafVehicleSeatUserComponent* const SeatUser = Character ? Character->FindComponentByClass<URafVehicleSeatUserComponent>() : nullptr;
	if (!SeatUser)
	{
		return;
	}

	SeatUser->SetSeat(Occupant == Character ? nullptr : this);

	Super::Interact_Implementation(Interactor);
}

void URafVehicleSeatComponent::GetOutputs(TArray<FName>& OutOutputs) const
{
	OutOutputs = { OutputForward, OutputRight, OutputUp };
}

bool URafVehicleSeatComponent::GetOutputValue(FName Output, float& OutValue) const
{
	if (Output == OutputForward)
	{
		OutValue = Input.X;
	}
	else if (Output == OutputRight)
	{
		OutValue = Input.Y;
	}
	else if (Output == OutputUp)
	{
		OutValue = Input.Z;
	}
	else
	{
		return false;
	}
	return true;
}

void URafVehicleSeatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafVehicleSeatComponent, Occupant);
}

void URafVehicleSeatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	const AActor* const Owner = GetOwner();
	if (Occupant && Owner && Owner->HasAuthority())
	{
		if (URafVehicleSeatUserComponent* const SeatUser = Occupant->FindComponentByClass<URafVehicleSeatUserComponent>())
		{
			SeatUser->SetSeat(nullptr);
		}
	}

	Super::EndPlay(EndPlayReason);
}
