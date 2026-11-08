// Copyright Epic Games, Inc. All Rights Reserved.


#include "RafPlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "InputMappingContext.h"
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

void ARafPlayerController::ClientDebugSetMaxFlySpeed_Implementation(float Speed)
{
#if !UE_BUILD_SHIPPING
	const ACharacter* const PossessedCharacter = GetCharacter();
	if (UCharacterMovementComponent* const Movement = PossessedCharacter ? PossessedCharacter->GetCharacterMovement() : nullptr)
	{
		Movement->MaxFlySpeed = Speed;
	}
#endif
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
	// next, the pawn is destroyed (a client that left) or unpossessed (the host's own player, whose local player is
	// removed before the world closes), and then Logout runs, so this is the last moment to read the pawn
	if (HasAuthority())
	{
		if (URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
		{
			Saves->StorePlayer(this);
			Saves->SaveWorld(TEXT("player left"));
		}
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

	// the menu blocks every character control; the controller's own bindings, Esc among them, keep working
	APawn* const PawnToBlock = bMenuOpen ? GetPawn() : nullptr;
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
