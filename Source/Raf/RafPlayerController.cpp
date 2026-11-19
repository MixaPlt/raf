// Copyright Epic Games, Inc. All Rights Reserved.


#include "RafPlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/FloatingPawnMovement.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpectatorPawn.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Blueprint/UserWidget.h"
#include "RafInventoryScreenComponent.h"
#include "RafPlayerCameraManager.h"
#include "RafSaveSubsystem.h"
#include "RafSessionSubsystem.h"
#include "Raf.h"
#include "Widgets/Input/SVirtualJoystick.h"

namespace RafPlayerControllerPrivate
{
	/** Z-order of the in-game menu on the player's screen: above the HUD (0), so its blur covers it */
	constexpr int32 GameMenuZOrder = 10;
}

ARafPlayerController::ARafPlayerController()
{
	// the inventory screen lives here rather than on the pawn, so it survives respawns
	InventoryScreen = CreateDefaultSubobject<URafInventoryScreenComponent>(TEXT("InventoryScreen"));

	// so does the in-game menu, which also has to work without a pawn
	GameMenu = CreateDefaultSubobject<URafGameMenuComponent>(TEXT("GameMenu"));

	// applies the field of view setting to whatever camera the player views through
	PlayerCameraManagerClass = ARafPlayerCameraManager::StaticClass();
}

void ARafPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// only spawn the HUD on local player controllers
	if (IsLocalPlayerController() && HUDWidgetClass)
	{
		HUDWidget = CreateWidget<UUserWidget>(this, HUDWidgetClass);

		if (HUDWidget)
		{
			HUDWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogRaf, Error, TEXT("Could not spawn HUD widget."));

		}
	}

	if (IsLocalPlayerController())
	{
		if (GameMenuWidgetClass)
		{
			GameMenuWidget = CreateWidget<UUserWidget>(this, GameMenuWidgetClass);

			if (GameMenuWidget)
			{
				GameMenuWidget->AddToPlayerScreen(RafPlayerControllerPrivate::GameMenuZOrder);
			}
			else
			{
				UE_LOG(LogRaf, Error, TEXT("Could not spawn the game menu widget."));
			}
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("%s has no Game Menu Widget Class, so Esc opens an invisible menu."), *GetName());
		}

		// the screens hold their own state, and the cursor and input follow whichever of them is open
		InventoryScreen->OnInventoryScreenChanged.AddUniqueDynamic(this, &ARafPlayerController::HandleInventoryScreenChanged);
		GameMenu->OnGameMenuChanged.AddUniqueDynamic(this, &ARafPlayerController::HandleGameMenuChanged);
		OnPossessedPawnChanged.AddUniqueDynamic(this, &ARafPlayerController::HandlePossessedPawnChanged);
	}

	// only spawn touch controls on local player controllers
	if (IsLocalPlayerController() && ShouldUseTouchControls())
	{
		// spawn the mobile controls widget
		MobileControlsWidget = CreateWidget<UUserWidget>(this, MobileControlsWidgetClass);

		if (MobileControlsWidget)
		{
			// add the controls to the player screen
			MobileControlsWidget->AddToPlayerScreen(0);

		} else {

			UE_LOG(LogRaf, Error, TEXT("Could not spawn mobile controls widget."));

		}

	}
}

void ARafPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	// only add IMCs for local player controllers
	if (IsLocalPlayerController())
	{
		// Add Input Mapping Contexts
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
			{
				Subsystem->AddMappingContext(CurrentContext, 0);
			}

			// only add these IMCs if we're not using mobile touch input
			if (!ShouldUseTouchControls())
			{
				for (UInputMappingContext* CurrentContext : MobileExcludedMappingContexts)
				{
					Subsystem->AddMappingContext(CurrentContext, 0);
				}
			}
		}
	}

	// bound here rather than on the pawn: the menu turns the pawn's input off, and has to work without a pawn
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (GameMenuAction)
		{
			EnhancedInputComponent->BindAction(GameMenuAction, ETriggerEvent::Started, this, &ARafPlayerController::DoGameMenu);
		}
		else if (IsLocalPlayerController())
		{
			UE_LOG(LogRaf, Warning, TEXT("%s has no Game Menu Action, so Esc doesn't open the menu."), *GetName());
		}
	}
}

void ARafPlayerController::DoGameMenu()
{
	// Esc backs out one layer at a time. During an item drag it never gets here: Slate uses it to cancel the drag
	if (GameMenu->IsOpen())
	{
		GameMenu->Back();
	}
	else if (InventoryScreen->IsOpen())
	{
		InventoryScreen->Close();
	}
	else
	{
		GameMenu->Open();
	}
}

bool ARafPlayerController::BeginNoclip(float Speed, FString& OutError)
{
	if (!HasAuthority())
	{
		OutError = TEXT("only the server changes noclip");
		return false;
	}

	if (IsNoclipping())
	{
		OutError = TEXT("already in noclip");
		return false;
	}

	ACharacter* const Body = GetCharacter();
	if (!IsValid(Body))
	{
		OutError = TEXT("has no character to leave");
		return false;
	}

	// the spectator's own speed unless one is given, so it's above 0 either way: 0 means noclip is off
	const AGameStateBase* const GameState = GetWorld()->GetGameState();
	const ASpectatorPawn* const SpectatorDefaults = (GameState && GameState->SpectatorClass) ? GameState->SpectatorClass->GetDefaultObject<ASpectatorPawn>() : nullptr;
	const UPawnMovementComponent* const SpectatorMovement = SpectatorDefaults ? SpectatorDefaults->GetMovementComponent() : nullptr;
	const float OwnSpeed = SpectatorMovement ? SpectatorMovement->GetMaxSpeed() : 0.f;
	if (Speed <= 0.f && OwnSpeed <= 0.f)
	{
		OutError = TEXT("the game mode's Spectator Class has no speed of its own, so give one");
		return false;
	}

	NoclipSpeed = Speed > 0.f ? Speed : OwnSpeed;
	NoclipCharacter = Body;

	// the character waits where it is, out of sight and out of the way. Collision doesn't replicate, so other clients'
	// copies keep theirs, but the server's, which decides where everyone goes, has none
	if (UCharacterMovementComponent* const Movement = Body->GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	Body->SetActorHiddenInGame(true);
	Body->SetActorEnableCollision(false);

	// a client reports its spectator's view every quarter second; until the first report, it's where the eyes were
	LastSpectatorSyncLocation = Body->GetPawnViewLocation();
	LastSpectatorSyncRotation = GetControlRotation();

	// unpossesses the character. The player's own machine spawns the spectator: the host's right here, a client's
	// once the noclip speed and the loss of its pawn have both reached it (UpdateNoclipState)
	ChangeState(NAME_Spectating);
	ForceNetUpdate();

	// the host's own menu, if open, blocks the new spectator too
	UpdateUIInput();
	return true;
}

bool ARafPlayerController::EndNoclip(FString& OutError)
{
	if (!HasAuthority() || !IsNoclipping())
	{
		OutError = TEXT("not in noclip");
		return false;
	}

	ACharacter* const Body = NoclipCharacter.Get();
	if (!IsValid(Body) || Body->IsActorBeingDestroyed())
	{
		// nothing should destroy a hidden character, but if something did, a new one beats staying a spectator
		UE_LOG(LogRaf, Warning, TEXT("Noclip: the character '%s' left is gone, so they start over in a new one"), *GetName());
		NoclipSpeed = 0.f;
		NoclipCharacter = nullptr;
		if (AGameModeBase* const GameMode = GetWorld()->GetAuthGameMode())
		{
			GameMode->RestartPlayer(this);
		}
		ForceNetUpdate();
		return true;
	}

	// the character's eyes go where the spectator is: the host's camera, or the view a client last reported
	FVector ViewLocation;
	FRotator ViewRotation;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector Destination = ViewLocation - FVector(0.0, 0.0, Body->BaseEyeHeight);

	// with collision back on, the teleport looks for room nearby, and fails where there's none
	Body->SetActorEnableCollision(true);
	if (!Body->TeleportTo(Destination, FRotator(0.0, ViewRotation.Yaw, 0.0)))
	{
		Body->SetActorEnableCollision(false);
		OutError = FString::Printf(TEXT("the character doesn't fit at %s. Fly somewhere open and try again."), *ViewLocation.ToCompactString());
		return false;
	}

	Body->SetActorHiddenInGame(false);
	NoclipSpeed = 0.f;
	NoclipCharacter = nullptr;

	// back to playing: Restart gives the character its default movement mode, and ClientRestart ends a client's
	// spectating, which destroys its spectator
	Possess(Body);
	ForceNetUpdate();
	return true;
}

void ARafPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// a player controller only reaches its own player's machine
	DOREPLIFETIME(ARafPlayerController, NoclipSpeed);
}

ASpectatorPawn* ARafPlayerController::SpawnSpectatorPawn()
{
	ASpectatorPawn* const Spectator = Super::SpawnSpectatorPawn();
	if (Spectator && IsNoclipping())
	{
		// the engine's spectator is blocked by WorldStatic, which the terrain is
		Spectator->SetActorEnableCollision(false);

		// it starts and stops as quickly at the noclip speed as at its own
		if (UFloatingPawnMovement* const Movement = Cast<UFloatingPawnMovement>(Spectator->GetMovementComponent()))
		{
			if (Movement->MaxSpeed > 0.f)
			{
				const float Scale = NoclipSpeed / Movement->MaxSpeed;
				Movement->Acceleration *= Scale;
				Movement->Deceleration *= Scale;
			}
			Movement->MaxSpeed = NoclipSpeed;
		}
	}

	return Spectator;
}

void ARafPlayerController::OnRep_NoclipSpeed()
{
	UpdateNoclipState();
}

void ARafPlayerController::UpdateNoclipState()
{
	// the server changes its own state in BeginNoclip
	if (HasAuthority() || !IsLocalPlayerController())
	{
		return;
	}

	// the replicated pawn and the noclip speed may arrive in either order. Spectating spawns the spectator where the
	// camera was when the pawn went away
	if (IsNoclipping() && !GetPawn() && !IsInState(NAME_Spectating))
	{
		ChangeState(NAME_Spectating);

		// an open menu blocks the new spectator too
		UpdateUIInput();
	}
}

void ARafPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason)
{
	// the engine drops the reason, so keep it for the main menu's status line
	const UGameInstance* const GameInstance = GetGameInstance();
	if (URafSessionSubsystem* const Sessions = GameInstance ? GameInstance->GetSubsystem<URafSessionSubsystem>() : nullptr)
	{
		Sessions->SetReturnReason(ReturnReason);
	}

	Super::ClientReturnToMainMenuWithTextReason_Implementation(ReturnReason);
}

void ARafPlayerController::Destroyed()
{
	// next, the pawn is destroyed (a client that left) or unpossessed (the host's own player), and then Logout runs, so
	// this is the last moment to read the pawn. The host's player gets here before the world begins tearing down only
	// when its window closes first: Stop with only the host's PIE window open, Quit Game in that window, or closing a
	// Standalone or packaged game's window. Otherwise the closing save comes first and stores the host's record
	if (HasAuthority())
	{
		if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
		{
			Saves->StorePlayer(this);
			Saves->SaveWorld(TEXT("player left"));
		}

		// the engine takes only a possessed pawn away with its player
		if (ACharacter* const Body = NoclipCharacter.Get())
		{
			Body->Destroy();
		}
		NoclipCharacter = nullptr;
	}

	Super::Destroyed();
}

bool ARafPlayerController::ShouldUseTouchControls() const
{
	// are we on a mobile platform? Should we force touch?
	return SVirtualJoystick::ShouldDisplayTouchInterface() || bForceTouchControls;
}

void ARafPlayerController::HandleInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container)
{
	UpdateUIInput();
}

void ARafPlayerController::HandleGameMenuChanged(bool bIsOpen, ERafGameMenuPage Page)
{
	UpdateUIInput();
}

void ARafPlayerController::HandlePossessedPawnChanged(APawn* PreviousPawn, APawn* PossessedPawn)
{
	UpdateUIInput();
	UpdateNoclipState();
}

void ARafPlayerController::UpdateUIInput()
{
	if (!IsLocalPlayerController())
	{
		return;
	}

	const bool bMenuOpen = GameMenu->IsOpen();
	const bool bWantsUIInput = bMenuOpen || InventoryScreen->IsOpen();

	// setting an input mode resets focus and mouse capture, so only change it when a screen opens or the last one closes
	if (bWantsUIInput != bUIInputApplied)
	{
		if (bWantsUIInput)
		{
			SetInputMode(FInputModeGameAndUI());
		}
		else
		{
			SetInputMode(FInputModeGameOnly());
		}

		SetShowMouseCursor(bWantsUIInput);
		bUIInputApplied = bWantsUIInput;
	}

	// the menu blocks every character control, the noclip spectator's too; the controller's own bindings, Esc among
	// them, keep working
	APawn* const PawnToBlock = bMenuOpen ? GetPawnOrSpectator() : nullptr;
	if (InputBlockedPawn.Get() != PawnToBlock)
	{
		if (APawn* const UnblockedPawn = InputBlockedPawn.Get())
		{
			// null, because the pawn may already belong to no controller
			UnblockedPawn->EnableInput(nullptr);
		}

		if (PawnToBlock)
		{
			PawnToBlock->DisableInput(this);
		}

		InputBlockedPawn = PawnToBlock;
	}
}
