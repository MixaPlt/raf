#include "RafVehiclePassengerComponent.h"
#include "RafVehicle.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interfaces/MovementBaseInterface.h"
#include "Raf.h"

FRafPassengerMovementSettings FRafPassengerMovementSettings::From(const UCharacterMovementComponent& Movement)
{
	FRafPassengerMovementSettings Settings;
	Settings.bStayBasedInAir = Movement.bStayBasedInAir;
	Settings.StayBasedInAirHeight = Movement.StayBasedInAirHeight;
	Settings.bBaseOnAttachmentRoot = Movement.bBaseOnAttachmentRoot;
	Settings.bBasedMovementIgnorePhysicsBase = Movement.bBasedMovementIgnorePhysicsBase;
	return Settings;
}

void FRafPassengerMovementSettings::ApplyTo(UCharacterMovementComponent& Movement) const
{
	Movement.bStayBasedInAir = bStayBasedInAir;
	Movement.StayBasedInAirHeight = StayBasedInAirHeight;
	Movement.bBaseOnAttachmentRoot = bBaseOnAttachmentRoot;
	Movement.bBasedMovementIgnorePhysicsBase = bBasedMovementIgnorePhysicsBase;
}

URafVehiclePassengerComponent::URafVehiclePassengerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

ARafVehicle* URafVehiclePassengerComponent::GetVehicle() const
{
	return CurrentVehicle.Get();
}

void URafVehiclePassengerComponent::EnterVehicle(ARafVehicle* Vehicle)
{
	ARafVehicle* const OldVehicle = CurrentVehicle.Get();
	UCharacterMovementComponent* Movement = GetCharacterMovement();

	if (!Vehicle || Vehicle == OldVehicle || !Movement)
	{
		return;
	}

	// remember the character's own settings, not the ones a previous vehicle applied
	if (!bHasSavedMovementSettings)
	{
		SavedMovementSettings = FRafPassengerMovementSettings::From(*Movement);
		bHasSavedMovementSettings = true;
	}

	// stay based on the vehicle while jumping or falling, so the character keeps moving with it.
	// Basing on the hull (the attachment root) makes leaving add the vehicle's linear and angular velocity,
	// and ignoring the vehicle while following it keeps its own walls from blocking that move when it turns
	FRafPassengerMovementSettings VehicleSettings;
	VehicleSettings.bStayBasedInAir = true;
	VehicleSettings.StayBasedInAirHeight = Vehicle->GetPassengerStayBasedInAirHeight();
	VehicleSettings.bBaseOnAttachmentRoot = true;
	VehicleSettings.bBasedMovementIgnorePhysicsBase = true;
	VehicleSettings.ApplyTo(*Movement);

	CurrentVehicle = Vehicle;

	UE_LOG(LogRaf, Log, TEXT("%s boarded %s"), *GetNameSafe(GetOwner()), *GetNameSafe(Vehicle));
	OnVehicleChanged.Broadcast(Vehicle, OldVehicle);
}

void URafVehiclePassengerComponent::ExitVehicle(ARafVehicle* Vehicle)
{
	if (!Vehicle || Vehicle != CurrentVehicle.Get())
	{
		return;
	}

	// vehicles side by side: if the character is still inside another boarding volume, move over to that vehicle
	if (ARafVehicle* OtherVehicle = FindOtherOverlappingVehicle(Vehicle))
	{
		EnterVehicle(OtherVehicle);
		return;
	}

	if (ACharacter* Character = GetCharacter())
	{
		ReleaseFromVehicleBase(*Character, *Vehicle);
	}

	RestoreMovementSettings();
	CurrentVehicle = nullptr;

	UE_LOG(LogRaf, Log, TEXT("%s left %s"), *GetNameSafe(GetOwner()), *GetNameSafe(Vehicle));
	OnVehicleChanged.Broadcast(nullptr, Vehicle);
}

void URafVehiclePassengerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RestoreMovementSettings();
	CurrentVehicle = nullptr;

	Super::EndPlay(EndPlayReason);
}

ACharacter* URafVehiclePassengerComponent::GetCharacter() const
{
	return Cast<ACharacter>(GetOwner());
}

UCharacterMovementComponent* URafVehiclePassengerComponent::GetCharacterMovement() const
{
	const ACharacter* Character = GetCharacter();
	return Character ? Character->GetCharacterMovement() : nullptr;
}

void URafVehiclePassengerComponent::ReleaseFromVehicleBase(ACharacter& Character, const ARafVehicle& Vehicle) const
{
	// walking characters change base through floor detection. Airborne ones stay based on the vehicle,
	// and nothing checks that base any more once bStayBasedInAir is restored, so let them go here
	UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	if (!Movement || !Movement->IsFalling())
	{
		return;
	}

	const UActorComponent* BaseComponent = Cast<UActorComponent>(Character.GetMovementBaseObject());
	if (BaseComponent && BaseComponent->GetOwner() == &Vehicle)
	{
		Movement->ApplyImpartedMovementBaseVelocity();

		FMovementBaseInterfaceData NoBase;
		Movement->SetBase(&NoBase);
	}
}

ARafVehicle* URafVehiclePassengerComponent::FindOtherOverlappingVehicle(const ARafVehicle* Excluded) const
{
	const ACharacter* Character = GetCharacter();
	if (!Character)
	{
		return nullptr;
	}

	TArray<UPrimitiveComponent*> OverlappingComponents;
	Character->GetCapsuleComponent()->GetOverlappingComponents(OverlappingComponents);

	for (const UPrimitiveComponent* OtherComp : OverlappingComponents)
	{
		ARafVehicle* OtherVehicle = Cast<ARafVehicle>(OtherComp->GetOwner());
		if (OtherVehicle && OtherVehicle != Excluded && OtherComp == OtherVehicle->GetBoardingVolume())
		{
			return OtherVehicle;
		}
	}

	return nullptr;
}

void URafVehiclePassengerComponent::RestoreMovementSettings()
{
	if (!bHasSavedMovementSettings)
	{
		return;
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		SavedMovementSettings.ApplyTo(*Movement);
	}

	bHasSavedMovementSettings = false;
}
