// Copyright Epic Games, Inc. All Rights Reserved.

#include "RafCharacter.h"
#include "Engine/LocalPlayer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "RafCharacterMovementComponent.h"
#include "RafVehicle.h"
#include "RafVehiclePassengerComponent.h"
#include "RafVehicleSeatUserComponent.h"
#include "RafInteractorComponent.h"
#include "RafInventoryComponent.h"
#include "RafInventoryUserComponent.h"
#include "RafInventoryScreenComponent.h"
#include "RafCameraZoomComponent.h"
#include "RafGrabberComponent.h"
#include "Raf.h"

ARafCharacter::ARafCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<URafCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->MaxWalkSpeed = 500.f;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// a swimmer who lets go stops within about a meter
	GetCharacterMovement()->BrakingDecelerationSwimming = 400.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 400.0f;
	CameraBoom->bUsePawnControlRotation = true;

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	// Let the player move the camera closer or farther
	CameraZoom = CreateDefaultSubobject<URafCameraZoomComponent>(TEXT("CameraZoom"));

	// Report which vehicle the character rides. Riding itself is the movement component's
	VehiclePassenger = CreateDefaultSubobject<URafVehiclePassengerComponent>(TEXT("VehiclePassenger"));

	// Let the character take vehicle seats and steer from them
	VehicleSeatUser = CreateDefaultSubobject<URafVehicleSeatUserComponent>(TEXT("VehicleSeatUser"));

	// Let the character interact with doors, levers and other interactables
	Interactor = CreateDefaultSubobject<URafInteractorComponent>(TEXT("Interactor"));

	// Give the character a main inventory and a hotbar. Pickups fill the main inventory first, and
	// only the owning player's machine receives their contents
	Inventory = CreateDefaultSubobject<URafInventoryComponent>(TEXT("Inventory"));
	Inventory->DisplayName = NSLOCTEXT("RafInventory", "PlayerInventory", "Inventory");
	Inventory->SlotCount = 24;
	Inventory->PickupPriority = 1;
	Inventory->bReplicateToOwnerOnly = true;

	Hotbar = CreateDefaultSubobject<URafInventoryComponent>(TEXT("Hotbar"));
	Hotbar->DisplayName = NSLOCTEXT("RafInventory", "Hotbar", "Hotbar");
	Hotbar->SlotCount = 8;
	Hotbar->PickupPriority = 0;
	Hotbar->bReplicateToOwnerOnly = true;

	// Let the character move items between its inventories and open containers
	InventoryUser = CreateDefaultSubobject<URafInventoryUserComponent>(TEXT("InventoryUser"));

	// Let the character hold, drop and throw grabbable items
	Grabber = CreateDefaultSubobject<URafGrabberComponent>(TEXT("Grabber"));

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character)
	// are set in the derived blueprint asset named BP_Character (to avoid direct content references in C++)
}

void ARafCharacter::PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker)
{
	Super::PreReplication(ChangedPropertyTracker);

	// A reference to ground that exists on one machine only, such as a generated terrain chunk, arrives as nothing, and
	// a client told about a base it can't find skips simulating this character between updates. Ground that never moves
	// isn't needed on clients at all, since positions on it are absolute, so send it as no base. Moving bases and bases
	// that can be sent, such as vehicle hulls and level geometry, replicate as before.
	// A base that's gone, such as a vehicle destroyed without letting its riders go, leaves clients waiting the same way,
	// so it's sent as no base too.
	FBasedMovementInfo& ReplicatedBase = GetReplicatedBasedMovement_Mutable();
	const UObject* const BaseObject = ReplicatedBase.MovementBaseInterfaceData.PhysicsObjectOwner.Get();
	const bool bStaticLocalBase = BaseObject && !ReplicatedBase.HasRelativeLocation() && !BaseObject->IsSupportedForNetworking();
	const bool bDeadBase = !ReplicatedBase.MovementBaseInterfaceData.IsValid() && ReplicatedBase.bServerHasBaseComponent;
	if (bStaticLocalBase || bDeadBase)
	{
		ReplicatedBase.MovementBaseInterfaceData.Clear();
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		ReplicatedBase.MovementBase = nullptr;
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
		ReplicatedBase.BoneName = NAME_None;
		ReplicatedBase.bServerHasBaseComponent = false;
		// stepping from one chunk to the next is then no change at all, so nothing is sent
		ReplicatedBase.BaseID = 0;
	}
}

bool ARafCharacter::IsBasedOnActor(const AActor* Other) const
{
	if (Super::IsBasedOnActor(Other))
	{
		return true;
	}

	// the engine asks this in two places. Moves that ignore bases, such as following a moving base, skip hits on what the
	// character is based on: that covers the vehicle's own collision, but mounted attachments are actors of their own and
	// would stop the follow move whenever the vehicle turns. Walking still collides with them as usual. Pawn relevancy
	// (APawn::IsNetRelevantFor) asks too: a pawn attached to the vehicle would stay relevant to its riders, and riders
	// would stay relevant to anyone whose view target is attached to the vehicle. Nothing like that is attached yet
	const URafCharacterMovementComponent* const RafMovement = Cast<URafCharacterMovementComponent>(GetCharacterMovement());
	const ARafVehicle* const Vehicle = RafMovement ? RafMovement->GetRidingVehicle() : nullptr;
	return Vehicle && Other && Other != Vehicle && Other->IsAttachedTo(Vehicle);
}

void ARafCharacter::BaseChange()
{
	Super::BaseChange();

	// here rather than in the movement component, because simulated proxies get their base through replication, which
	// never calls the movement component's SetBase
	if (URafCharacterMovementComponent* const RafMovement = Cast<URafCharacterMovementComponent>(GetCharacterMovement()))
	{
		RafMovement->UpdateRiding();
	}
}

void ARafCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Swimming up and down while the key is held. IA_Jump has Pressed and Released triggers, so it reports a held key
		// as Ongoing, and an action without triggers as Triggered: either way, one call per frame
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Triggered, this, &ARafCharacter::SwimUp);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Ongoing, this, &ARafCharacter::SwimUp);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Triggered, this, &ARafCharacter::SwimDown);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Ongoing, this, &ARafCharacter::SwimDown);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ARafCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ARafCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ARafCharacter::Look);

		// Interacting
		EnhancedInputComponent->BindAction(InteractAction, ETriggerEvent::Started, this, &ARafCharacter::DoInteract);

		// Inventory screen. Started fires once per press; Triggered would toggle every frame while the key is held
		EnhancedInputComponent->BindAction(ToggleInventoryAction, ETriggerEvent::Started, this, &ARafCharacter::DoToggleInventory);

		// Camera zoom
		EnhancedInputComponent->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ARafCharacter::Zoom);

		// Grabbing, letting go and throwing, once per press
		EnhancedInputComponent->BindAction(GrabAction, ETriggerEvent::Started, this, &ARafCharacter::DoGrab);
		EnhancedInputComponent->BindAction(AttackAction, ETriggerEvent::Started, this, &ARafCharacter::DoAttack);
		EnhancedInputComponent->BindAction(SecondaryAttackAction, ETriggerEvent::Started, this, &ARafCharacter::DoSecondaryAttack);
	}
	else
	{
		UE_LOG(LogRaf, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void ARafCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void ARafCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void ARafCharacter::Zoom(const FInputActionValue& Value)
{
	DoZoom(Value.Get<float>());
}

void ARafCharacter::SwimUp(const FInputActionValue& Value)
{
	// IA_Jump's Released trigger reports the release as Triggered with the key up
	if (Value.Get<bool>())
	{
		DoSwimVertical(1.0f);
	}
}

void ARafCharacter::SwimDown(const FInputActionValue& Value)
{
	if (Value.Get<bool>())
	{
		DoSwimVertical(-1.0f);
	}
}

void ARafCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// in a seat, the movement keys are the seat's
		if (VehicleSeatUser->GetSeat())
		{
			VehicleSeatUser->AddSeatInput(FVector(Forward, Right, 0.0));
			return;
		}

		// climbers go up with forward and down with back, wherever the camera looks; sideways does nothing (the user's call)
		const URafCharacterMovementComponent* const RafMovement = Cast<URafCharacterMovementComponent>(GetCharacterMovement());
		if (RafMovement && RafMovement->IsClimbing())
		{
			AddMovementInput(-RafMovement->GetGravityDirection(), Forward);
			return;
		}

		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector. Swimmers go where the camera looks, up and down included; on foot, forward stays level
		const bool bSwimming = GetCharacterMovement()->IsSwimming();
		const FVector ForwardDirection = FRotationMatrix(bSwimming ? FRotator(Rotation.Pitch, Rotation.Yaw, 0) : YawRotation).GetUnitAxis(EAxis::X);

		// get right vector, level either way
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void ARafCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		// add yaw and pitch input to controller
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void ARafCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void ARafCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void ARafCharacter::DoSwimVertical(float Up)
{
	if (VehicleSeatUser->GetSeat())
	{
		VehicleSeatUser->AddSeatInput(FVector(0.0, 0.0, Up));
		return;
	}

	// only swimmers move this way; on foot, walking and falling drop vertical input anyway
	if (GetCharacterMovement()->IsSwimming())
	{
		AddMovementInput(FVector::UpVector, Up);
	}
}

void ARafCharacter::DoInteract()
{
	// interact with whatever the character is looking at
	Interactor->Interact();
}

void ARafCharacter::DoToggleInventory()
{
	// the inventory screen belongs to the player controller, so it survives pawn changes
	if (URafInventoryScreenComponent* InventoryScreen = URafInventoryScreenComponent::FindForController(GetController()))
	{
		InventoryScreen->Toggle();
	}
}

void ARafCharacter::DoZoom(float Steps)
{
	CameraZoom->Zoom(Steps);
}

void ARafCharacter::DoGrab()
{
	// Grab again lets go
	if (Grabber->GetHeldItem())
	{
		Grabber->Release();
		return;
	}

	Interactor->Interact(ERafInteractionInput::Grab);
}

void ARafCharacter::DoAttack()
{
	// the inventory screen drags items with both mouse buttons
	const URafInventoryScreenComponent* const InventoryScreen = URafInventoryScreenComponent::FindForController(GetController());
	if (InventoryScreen && InventoryScreen->IsOpen())
	{
		return;
	}

	Grabber->Throw();
}

void ARafCharacter::DoSecondaryAttack()
{
	const URafInventoryScreenComponent* const InventoryScreen = URafInventoryScreenComponent::FindForController(GetController());
	if (InventoryScreen && InventoryScreen->IsOpen())
	{
		return;
	}

	Grabber->Release();
}
