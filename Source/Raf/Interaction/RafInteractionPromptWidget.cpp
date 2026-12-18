#include "RafInteractionPromptWidget.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"

FText URafInteractionPromptWidget::GetInteractKeyText() const
{
	return GetKeyText(ERafInteractionInput::Interact);
}

FText URafInteractionPromptWidget::GetKeyText(ERafInteractionInput Input) const
{
	const UInputAction* const Action = Input == ERafInteractionInput::Grab ? GrabAction.Get() : InteractAction.Get();
	const UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetOwningLocalPlayer());
	if (!Subsystem || !Action)
	{
		return NSLOCTEXT("RafInteraction", "UnboundKey", "?");
	}

	// prefer the keyboard and mouse key, since there's no device detection yet
	const TArray<FKey> Keys = Subsystem->QueryKeysMappedToAction(Action);
	const FKey* Key = Keys.FindByPredicate([](const FKey& Candidate) { return !Candidate.IsGamepadKey(); });
	if (!Key && Keys.Num() > 0)
	{
		Key = &Keys[0];
	}

	return Key ? Key->GetDisplayName(false) : NSLOCTEXT("RafInteraction", "UnboundKey", "?");
}

void URafInteractionPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// nothing is focused yet
	HandleFocusChanged(FRafInteractionFocus());

	// the pawn can change (or arrive later on clients), so follow whichever pawn the player controls
	if (APlayerController* Player = GetOwningPlayer())
	{
		BoundPlayer = Player;
		Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &URafInteractionPromptWidget::HandlePossessedPawnChanged);
		BindToPawn(Player->GetPawn());
	}
}

void URafInteractionPromptWidget::NativeDestruct()
{
	if (APlayerController* Player = BoundPlayer.Get())
	{
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &URafInteractionPromptWidget::HandlePossessedPawnChanged);
	}

	BoundPlayer.Reset();
	BindToPawn(nullptr);

	Super::NativeDestruct();
}

void URafInteractionPromptWidget::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	BindToPawn(NewPawn);
}

void URafInteractionPromptWidget::BindToPawn(APawn* Pawn)
{
	URafInteractorComponent* const NewInteractor = Pawn ? Pawn->FindComponentByClass<URafInteractorComponent>() : nullptr;
	if (NewInteractor == BoundInteractor.Get())
	{
		return;
	}

	if (URafInteractorComponent* OldInteractor = BoundInteractor.Get())
	{
		OldInteractor->OnFocusChanged.RemoveDynamic(this, &URafInteractionPromptWidget::HandleFocusChanged);
	}

	BoundInteractor = NewInteractor;

	if (NewInteractor)
	{
		NewInteractor->OnFocusChanged.AddUniqueDynamic(this, &URafInteractionPromptWidget::HandleFocusChanged);
		HandleFocusChanged(NewInteractor->GetFocus());
	}
	else
	{
		HandleFocusChanged(FRafInteractionFocus());
	}
}

void URafInteractionPromptWidget::HandleFocusChanged(const FRafInteractionFocus& Focus)
{
	const bool bVisible = IsValid(Focus.Interactable);

	FText Text;
	if (bVisible)
	{
		FFormatNamedArguments Arguments;
		Arguments.Add(TEXT("Key"), GetKeyText(Focus.Prompt.Input));
		Arguments.Add(TEXT("Action"), Focus.Prompt.ActionText);
		Text = FText::Format(PromptFormat, Arguments);
	}

	if (PromptText)
	{
		PromptText->SetText(Text);
	}

	// greyed out while the interactable can't be used, for example a locked door
	SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	SetRenderOpacity(Focus.bCanInteract ? 1.0f : 0.5f);

	OnPromptChanged(bVisible, Text, Focus.bCanInteract);
}
