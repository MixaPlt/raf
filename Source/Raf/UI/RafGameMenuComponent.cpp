#include "RafGameMenuComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

URafGameMenuComponent::URafGameMenuComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

URafGameMenuComponent* URafGameMenuComponent::FindForController(const AController* Controller)
{
	return Controller ? Controller->FindComponentByClass<URafGameMenuComponent>() : nullptr;
}

void URafGameMenuComponent::Open()
{
	if (!bIsOpen)
	{
		SetMenuState(true, ERafGameMenuPage::Main);
	}
}

void URafGameMenuComponent::Close()
{
	SetMenuState(false, ERafGameMenuPage::Main);
}

void URafGameMenuComponent::Back()
{
	if (bIsOpen)
	{
		// a page goes back to the buttons, and the buttons close the menu
		SetMenuState(Page != ERafGameMenuPage::Main, ERafGameMenuPage::Main, true);
	}
}

void URafGameMenuComponent::ShowPage(ERafGameMenuPage NewPage)
{
	SetMenuState(true, NewPage);
}

void URafGameMenuComponent::ContinueNavigation()
{
	if (bHasHeldNavigation)
	{
		bHasHeldNavigation = false;
		ApplyMenuState(bHeldIsOpen, HeldPage);
	}
}

void URafGameMenuComponent::SetMenuState(bool bNewIsOpen, ERafGameMenuPage NewPage, bool bBack)
{
	// a server also has the controllers of remote players, who have no screen here
	if (!IsLocalPlayerMenu())
	{
		return;
	}

	if (!bNewIsOpen)
	{
		NewPage = ERafGameMenuPage::Main;
	}

	const bool bLeavesSettings = bIsOpen && Page == ERafGameMenuPage::Settings && (!bNewIsOpen || NewPage != ERafGameMenuPage::Settings);
	if (bLeavesSettings && CanLeaveSettingsPage.IsBound())
	{
		// held until the settings page lets go; a later request replaces it
		bHasHeldNavigation = true;
		bHeldIsOpen = bNewIsOpen;
		HeldPage = NewPage;

		if (!CanLeaveSettingsPage.Execute(bBack))
		{
			return;
		}
	}

	bHasHeldNavigation = false;
	ApplyMenuState(bNewIsOpen, NewPage);
}

void URafGameMenuComponent::ApplyMenuState(bool bNewIsOpen, ERafGameMenuPage NewPage)
{
	if (bIsOpen == bNewIsOpen && Page == NewPage)
	{
		return;
	}

	bIsOpen = bNewIsOpen;
	Page = NewPage;

	// raf.UI.Debug is registered with the inventory screen
	static const IConsoleVariable* const DebugUI = IConsoleManager::Get().FindConsoleVariable(TEXT("raf.UI.Debug"));
	if (DebugUI && DebugUI->GetBool() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Cyan, FString::Printf(TEXT("%s game menu: %s, page %s"),
			*GetNameSafe(GetOwner()), bIsOpen ? TEXT("open") : TEXT("closed"), *UEnum::GetDisplayValueAsText(Page).ToString()));
	}

	OnGameMenuChanged.Broadcast(bIsOpen, Page);
}

bool URafGameMenuComponent::IsLocalPlayerMenu() const
{
	const APlayerController* const PlayerController = Cast<APlayerController>(GetOwner());
	return PlayerController && PlayerController->IsLocalController();
}
