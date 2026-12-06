#include "RafVehicleSeatUserComponent.h"
#include "RafCharacterMovementComponent.h"
#include "RafInteractorComponent.h"
#include "RafVehicleSeatComponent.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"

namespace RafVehicleSeatUserPrivate
{
	/** Steps the input is sent in, so a gamepad stick doesn't send every frame */
	constexpr double InputStep = 0.1;
}

URafVehicleSeatUserComponent::URafVehicleSeatUserComponent()
{
	// after the player controller's tick has run this frame's input. Only while seated, on the owning player's machine
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	// replicates the seat, and sends server RPCs
	SetIsReplicatedByDefault(true);
}

void URafVehicleSeatUserComponent::SetSeat(URafVehicleSeatComponent* NewSeat)
{
	ACharacter* const Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->HasAuthority() || Seat == NewSeat)
	{
		return;
	}

	if (Seat)
	{
		Seat->SetOccupant(nullptr);
	}

	Seat = NewSeat;

	if (Seat)
	{
		Seat->SetOccupant(Character);
	}

	// C++ RepNotifies don't run on the server
	HandleSeatChanged();
}

void URafVehicleSeatUserComponent::AddSeatInput(const FVector& SeatInput)
{
	PendingInput += SeatInput;
}

void URafVehicleSeatUserComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// input stops arriving while a menu blocks the pawn's input, which sends zero
	const FVector NewInput = PendingInput.BoundToBox(FVector(-1.0), FVector(1.0)).GridSnap(RafVehicleSeatUserPrivate::InputStep);
	PendingInput = FVector::ZeroVector;

	const APawn* const Pawn = Cast<APawn>(GetOwner());
	if (Seat && Pawn && Pawn->IsLocallyControlled() && !NewInput.Equals(SentInput, UE_KINDA_SMALL_NUMBER))
	{
		SentInput = NewInput;
		ServerSetSeatInput(NewInput);
	}
}

void URafVehicleSeatUserComponent::ServerSetSeatInput_Implementation(FVector_NetQuantize100 SeatInput)
{
	if (Seat)
	{
		Seat->SetInput(SeatInput);
	}
}

void URafVehicleSeatUserComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafVehicleSeatUserComponent, Seat);
}

void URafVehicleSeatUserComponent::OnRep_Seat()
{
	HandleSeatChanged();
}

void URafVehicleSeatUserComponent::HandleSeatChanged()
{
	// the seat starts from no input on the server too
	PendingInput = FVector::ZeroVector;
	SentInput = FVector::ZeroVector;

	if (const ACharacter* const Character = Cast<ACharacter>(GetOwner()))
	{
		// only the owning player's machine sends input. It took the seat through its own interaction, so it controls the
		// character by now
		SetComponentTickEnabled(Seat && Character->IsLocallyControlled());

		// simulated proxies take the replicated movement mode
		URafCharacterMovementComponent* const Movement = Cast<URafCharacterMovementComponent>(Character->GetCharacterMovement());
		if (Movement && Character->GetLocalRole() != ROLE_SimulatedProxy)
		{
			Movement->SetSeat(Seat);
		}

		// the occupant's Interact stands up, whatever it looks at
		URafInteractorComponent* const Interactor = Character->FindComponentByClass<URafInteractorComponent>();
		if (Interactor && Character->IsLocallyControlled())
		{
			Interactor->SetFocusOverride(Seat);
		}
	}
}

void URafVehicleSeatUserComponent::OnPawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (!NewController)
	{
		SetSeat(nullptr);
	}
}

void URafVehicleSeatUserComponent::BeginPlay()
{
	Super::BeginPlay();

	APawn* const Pawn = Cast<APawn>(GetOwner());
	if (Pawn && Pawn->HasAuthority())
	{
		Pawn->ReceiveControllerChangedDelegate.AddDynamic(this, &URafVehicleSeatUserComponent::OnPawnControllerChanged);
	}
}

void URafVehicleSeatUserComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APawn* const Pawn = Cast<APawn>(GetOwner()))
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &URafVehicleSeatUserComponent::OnPawnControllerChanged);
	}

	SetSeat(nullptr);

	Super::EndPlay(EndPlayReason);
}
