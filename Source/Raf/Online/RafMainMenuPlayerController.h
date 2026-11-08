#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RafMainMenuPlayerController.generated.h"

class URafMainMenuWidget;

/**
 *  Player controller for the main menu level. Shows the menu widget with the mouse cursor and UI-only input.
 *  Hands input back to the game when the menu level unloads, because the viewport keeps its input mode across map loads.
 */
UCLASS(abstract)
class ARafMainMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:

	/** Main menu widget to show */
	UPROPERTY(EditAnywhere, Category="UI")
	TSubclassOf<URafMainMenuWidget> MenuWidgetClass;

	/** Pointer to the menu widget */
	UPROPERTY()
	TObjectPtr<URafMainMenuWidget> MenuWidget;

	/** Shows the menu for the local player */
	virtual void BeginPlay() override;

	/** Hands input back to the game */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
