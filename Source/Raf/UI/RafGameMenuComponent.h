#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafGameMenuComponent.generated.h"

class AController;

/** Which page of the in-game menu shows next to its buttons */
UENUM(BlueprintType)
enum class ERafGameMenuPage : uint8
{
	/** Just the buttons */
	Main,

	/** The settings page */
	Settings,

	/** Asks whether to leave the session */
	ConfirmLeave,

	/** Asks whether to quit the game */
	ConfirmQuit
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRafGameMenuChangedSignature, bool, bIsOpen, ERafGameMenuPage, Page);

/** Asked before the menu leaves the settings page. bBack is true for Esc and Back. Returns false to stay on the page. */
DECLARE_DELEGATE_RetVal_OneParam(bool, FRafCanLeaveSettingsPage, bool /*bBack*/);

/**
 *  The local player's in-game menu: whether it's open, and which page shows next to its buttons. Lives on
 *  ARafPlayerController, so it outlives pawns. It's local state and doesn't replicate.
 *
 *  - Esc (ARafPlayerController::DoGameMenu) opens it on the local player's machine, and goes Back while it's open.
 *  - Back leaves a page for the buttons, and closes the menu from the buttons.
 *  - While it's open, ARafPlayerController shows the cursor and turns the possessed pawn's input off, so the
 *    character takes no controls. The game keeps running: the menu never pauses it.
 *
 *  URafGameMenuWidget shows the menu and its pages from OnGameMenuChanged.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafGameMenuComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called on the local player's machine when the menu opens, closes or changes page */
	UPROPERTY(BlueprintAssignable, Category="Game Menu")
	FRafGameMenuChangedSignature OnGameMenuChanged;

	/**
	 *  Asked before the menu leaves the settings page, however it leaves: Back, Esc, Resume or another page. Returning
	 *  false keeps the page, and whoever bound it calls ContinueNavigation once the page may go. The menu widget binds
	 *  it, so its settings screen can ask about unapplied changes first.
	 */
	FRafCanLeaveSettingsPage CanLeaveSettingsPage;

	/** Constructor */
	URafGameMenuComponent();

	/** Returns the game menu on Controller, or null */
	static URafGameMenuComponent* FindForController(const AController* Controller);

	/** Opens the menu on its buttons. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Game Menu")
	void Open();

	/** Closes the menu from any page. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Game Menu")
	void Close();

	/** Goes from a page back to the buttons, or closes the menu from the buttons. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Game Menu")
	void Back();

	/** Shows NewPage next to the buttons, opening the menu if it's closed. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Game Menu")
	void ShowPage(ERafGameMenuPage NewPage);

	/** Returns true while the menu is open */
	UFUNCTION(BlueprintPure, Category="Game Menu")
	bool IsOpen() const { return bIsOpen; }

	/** Returns the page the menu shows: Main while only the buttons show, and while the menu is closed */
	UFUNCTION(BlueprintPure, Category="Game Menu")
	ERafGameMenuPage GetPage() const { return Page; }

	/** Makes the latest menu change that CanLeaveSettingsPage held back. Local player only. */
	void ContinueNavigation();

private:

	/** Changes the state and broadcasts, asking CanLeaveSettingsPage first when the change leaves the settings page */
	void SetMenuState(bool bNewIsOpen, ERafGameMenuPage NewPage, bool bBack = false);

	/** Changes the state and broadcasts */
	void ApplyMenuState(bool bNewIsOpen, ERafGameMenuPage NewPage);

	/** Returns true when the owner is the local player's controller */
	bool IsLocalPlayerMenu() const;

	/** True while the menu is open */
	bool bIsOpen = false;

	/** Page shown next to the buttons */
	ERafGameMenuPage Page = ERafGameMenuPage::Main;

	/** True while a change that leaves the settings page waits for CanLeaveSettingsPage's owner */
	bool bHasHeldNavigation = false;

	/** The change that waits */
	bool bHeldIsOpen = false;
	ERafGameMenuPage HeldPage = ERafGameMenuPage::Main;
};
