#include "RafMainMenuPlayerController.h"
#include "RafMainMenuWidget.h"
#include "Raf.h"

void ARafMainMenuPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalPlayerController())
	{
		return;
	}

	if (!MenuWidgetClass)
	{
		UE_LOG(LogRaf, Error, TEXT("%s has no Menu Widget Class, so there's no main menu."), *GetName());
		return;
	}

	MenuWidget = CreateWidget<URafMainMenuWidget>(this, MenuWidgetClass);
	if (!MenuWidget)
	{
		UE_LOG(LogRaf, Error, TEXT("Could not spawn the main menu widget."));
		return;
	}

	MenuWidget->AddToPlayerScreen(0);

	// user widgets aren't focusable by default, and UI-only input focuses the menu
	MenuWidget->SetIsFocusable(true);

	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(MenuWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	SetShowMouseCursor(true);
}

void ARafMainMenuPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// the viewport keeps the UI-only mode across map loads, and the game map's controllers don't set one, so mouse look would stay off
	if (IsLocalPlayerController())
	{
		SetInputMode(FInputModeGameOnly());
		SetShowMouseCursor(false);
	}

	Super::EndPlay(EndPlayReason);
}
