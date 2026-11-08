#include "RafGameMenuWidget.h"
#include "RafSessionSubsystem.h"
#include "RafSettingsWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Raf.h"

void URafGameMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (ResumeButton)
	{
		ResumeButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleResumeClicked);
	}

	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleSettingsClicked);
	}

	if (LeaveButton)
	{
		LeaveButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleLeaveClicked);
	}

	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleQuitClicked);
	}

	if (SettingsBackButton)
	{
		SettingsBackButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleBackClicked);
	}

	if (CancelButton)
	{
		CancelButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleBackClicked);
	}

	if (ConfirmButton)
	{
		ConfirmButton->OnClicked.AddUniqueDynamic(this, &URafGameMenuWidget::HandleConfirmClicked);
	}

	URafGameMenuComponent* const Menu = URafGameMenuComponent::FindForController(GetOwningPlayer());
	GameMenu = Menu;

	if (Menu)
	{
		Menu->OnGameMenuChanged.AddUniqueDynamic(this, &URafGameMenuWidget::HandleGameMenuChanged);

		// unapplied settings get a question before the page goes, however the player leaves it
		if (SettingsScreen)
		{
			Menu->CanLeaveSettingsPage.BindUObject(this, &URafGameMenuWidget::CanLeaveSettingsPage);
		}

		HandleGameMenuChanged(Menu->IsOpen(), Menu->GetPage());
	}
	else
	{
		// nothing opens it without a game menu, so stay out of the way
		UE_LOG(LogRaf, Warning, TEXT("%s: the owning player has no game menu, so the menu never shows."), *GetName());
		HandleGameMenuChanged(false, ERafGameMenuPage::Main);
	}
}

void URafGameMenuWidget::NativeDestruct()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->OnGameMenuChanged.RemoveDynamic(this, &URafGameMenuWidget::HandleGameMenuChanged);

		if (Menu->CanLeaveSettingsPage.IsBoundToObject(this))
		{
			Menu->CanLeaveSettingsPage.Unbind();
		}
	}

	GameMenu.Reset();

	Super::NativeDestruct();
}

void URafGameMenuWidget::HandleGameMenuChanged(bool bIsOpen, ERafGameMenuPage Page)
{
	SetVisibility(bIsOpen ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);

	if (SettingsPage)
	{
		SettingsPage->SetVisibility(Page == ERafGameMenuPage::Settings ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	const bool bShowsSettings = bIsOpen && Page == ERafGameMenuPage::Settings;
	if (SettingsScreen && bShowsSettings != bSettingsPageShown)
	{
		if (bShowsSettings)
		{
			// the page shows what's applied now, even if settings changed elsewhere since it last showed
			SettingsScreen->BeginEditing();
		}
		else if (SettingsScreen->HasFocusedDescendants())
		{
			// a hidden key selector or list would keep keyboard focus, and Space would press it
			UWidgetBlueprintLibrary::SetFocusToGameViewport();
		}
	}

	bSettingsPageShown = bShowsSettings;

	const bool bConfirming = Page == ERafGameMenuPage::ConfirmLeave || Page == ERafGameMenuPage::ConfirmQuit;
	if (ConfirmPage)
	{
		ConfirmPage->SetVisibility(bConfirming ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (ConfirmText && bConfirming)
	{
		const FText& Question = Page == ERafGameMenuPage::ConfirmLeave ? LeaveConfirmText : QuitConfirmText;
		ConfirmText->SetText(IsHostingOthers()
			? FText::Format(NSLOCTEXT("RafUI", "ConfirmWithHostWarning", "{0}\n{1}"), Question, HostWarningText)
			: Question);
	}

	OnGameMenuChanged(bIsOpen, Page);
}

void URafGameMenuWidget::HandleResumeClicked()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->Close();
	}
}

void URafGameMenuWidget::HandleSettingsClicked()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->ShowPage(ERafGameMenuPage::Settings);
	}
}

void URafGameMenuWidget::HandleLeaveClicked()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->ShowPage(ERafGameMenuPage::ConfirmLeave);
	}
}

void URafGameMenuWidget::HandleQuitClicked()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->ShowPage(ERafGameMenuPage::ConfirmQuit);
	}
}

void URafGameMenuWidget::HandleBackClicked()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->Back();
	}
}

void URafGameMenuWidget::HandleConfirmClicked()
{
	const URafGameMenuComponent* const Menu = GameMenu.Get();
	const ERafGameMenuPage Page = Menu ? Menu->GetPage() : ERafGameMenuPage::Main;

	if (Page == ERafGameMenuPage::ConfirmLeave)
	{
		const UGameInstance* const GameInstance = GetGameInstance();
		if (URafSessionSubsystem* const Sessions = GameInstance ? GameInstance->GetSubsystem<URafSessionSubsystem>() : nullptr)
		{
			Sessions->LeaveGame();
		}
	}
	else if (Page == ERafGameMenuPage::ConfirmQuit)
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}
}

bool URafGameMenuWidget::CanLeaveSettingsPage(bool bBack)
{
	return !SettingsScreen || SettingsScreen->RequestLeave(bBack, FSimpleDelegate::CreateUObject(this, &URafGameMenuWidget::HandleSettingsLeaveAllowed));
}

void URafGameMenuWidget::HandleSettingsLeaveAllowed()
{
	if (URafGameMenuComponent* const Menu = GameMenu.Get())
	{
		Menu->ContinueNavigation();
	}
}

bool URafGameMenuWidget::IsHostingOthers() const
{
	const UWorld* const World = GetWorld();
	const AGameStateBase* const GameState = World ? World->GetGameState() : nullptr;
	return World && World->GetNetMode() == NM_ListenServer && GameState && GameState->PlayerArray.Num() > 1;
}
