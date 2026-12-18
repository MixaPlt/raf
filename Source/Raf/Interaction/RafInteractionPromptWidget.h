#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafInteractorComponent.h"
#include "RafInteractionPromptWidget.generated.h"

class APawn;
class APlayerController;
class UInputAction;
class UTextBlock;

/**
 *  HUD prompt for the interactable the local player is looking at, for example "Press 'E' to open door".
 *  Follows the interactor of whichever pawn the owning player controls.
 *
 *  Make a Widget Blueprint from it and add a TextBlock named PromptText, or implement OnPromptChanged
 *  to show the prompt yourself. The widget hides itself while nothing is focused.
 */
UCLASS(abstract)
class URafInteractionPromptWidget : public UUserWidget
{
	GENERATED_BODY()

protected:

	/** Input action whose key the prompt shows for interactables that take Interact */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TObjectPtr<UInputAction> InteractAction;

	/** Input action whose key the prompt shows for interactables that take Grab */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	TObjectPtr<UInputAction> GrabAction;

	/** Prompt text. {Key} becomes the key bound to the prompt's input action, and {Action} the interactable's action text. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction")
	FText PromptFormat = NSLOCTEXT("RafInteraction", "PromptFormat", "Press '{Key}' to {Action}");

	/** Optional text block that receives the formatted prompt */
	UPROPERTY(BlueprintReadOnly, Category="Interaction", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

public:

	/** Returns the display name of the key bound to InteractAction, for example "E" */
	UFUNCTION(BlueprintPure, Category="Interaction")
	FText GetInteractKeyText() const;

	/** Returns the display name of the key bound to Input's action, for example "G" for Grab */
	UFUNCTION(BlueprintPure, Category="Interaction")
	FText GetKeyText(ERafInteractionInput Input) const;

protected:

	/** Starts following the owning player's pawn */
	virtual void NativeConstruct() override;

	/** Stops following the owning player's pawn */
	virtual void NativeDestruct() override;

	/** Called whenever the prompt changes. bVisible is false while nothing is focused. Implement it for styling or animation. */
	UFUNCTION(BlueprintImplementableEvent, Category="Interaction")
	void OnPromptChanged(bool bVisible, const FText& Text, bool bCanInteract);

private:

	/** Moves over to the new pawn's interactor */
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	/** Updates the prompt */
	UFUNCTION()
	void HandleFocusChanged(const FRafInteractionFocus& Focus);

	/** Listens to the interactor on Pawn, or to nothing if Pawn is null or has none */
	void BindToPawn(APawn* Pawn);

	/** Player whose pawn changes the widget follows */
	TWeakObjectPtr<APlayerController> BoundPlayer;

	/** Interactor the widget currently shows */
	TWeakObjectPtr<URafInteractorComponent> BoundInteractor;
};
