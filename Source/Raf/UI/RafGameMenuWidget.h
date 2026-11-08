#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafGameMenuComponent.h"
#include "RafGameMenuWidget.generated.h"

class UButton;
class UTextBlock;
class UWidget;
class URafSettingsWidget;

/**
 *  Base class for the in-game menu (WBP_GameMenu). Follows the owning player's URafGameMenuComponent: the widget shows
 *  while the menu is open, and SettingsPage or ConfirmPage shows next to the buttons on those pages.
 *
 *  Resume closes the menu and Settings opens the settings page. Leave Session and Quit Game always ask first, on
 *  ConfirmPage; confirming leaves the session (URafSessionSubsystem::LeaveGame) or quits the game.
 *
 *  The settings page holds the settings screen (SettingsScreen). The widget loads it whenever the page opens, and
 *  the menu asks it before leaving the page, so unapplied changes get a question first.
 *
 *  Make a Widget Blueprint from it with Buttons named ResumeButton, SettingsButton, LeaveButton, QuitButton,
 *  SettingsBackButton, ConfirmButton and CancelButton, widgets named SettingsPage and ConfirmPage, and a TextBlock
 *  named ConfirmText. Optionally put a URafSettingsWidget named SettingsScreen on the settings page. Its background
 *  should be Visible, so the menu takes the clicks while it shows.
 */
UCLASS(abstract)
class URafGameMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Question asked before leaving the session */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Game Menu")
	FText LeaveConfirmText = NSLOCTEXT("RafUI", "LeaveConfirm", "Leave this game and go back to the main menu?");

	/** Question asked before quitting the game */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Game Menu")
	FText QuitConfirmText = NSLOCTEXT("RafUI", "QuitConfirm", "Quit the game?");

	/** Added under either question while the player hosts and other players are connected */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Game Menu")
	FText HostWarningText = NSLOCTEXT("RafUI", "HostWarning", "You're the host, so everyone else goes back to their main menu too.");

protected:

	/** Closes the menu */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> ResumeButton;

	/** Opens the settings page */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> SettingsButton;

	/** Asks whether to leave the session */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> LeaveButton;

	/** Asks whether to quit the game */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> QuitButton;

	/** The settings page, shown next to the buttons */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UWidget> SettingsPage;

	/** Goes from the settings page back to the buttons */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> SettingsBackButton;

	/** The settings screen on the settings page */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidgetOptional))
	TObjectPtr<URafSettingsWidget> SettingsScreen;

	/** The confirmation page, shown next to the buttons before leaving or quitting */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UWidget> ConfirmPage;

	/** The question on the confirmation page */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UTextBlock> ConfirmText;

	/** Leaves the session or quits the game, whichever the confirmation page asks about */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> ConfirmButton;

	/** Goes from the confirmation page back to the buttons */
	UPROPERTY(BlueprintReadOnly, Category="Game Menu", meta=(BindWidget))
	TObjectPtr<UButton> CancelButton;

	/** Binds the buttons and starts following the owning player's game menu */
	virtual void NativeConstruct() override;

	/** Stops following it */
	virtual void NativeDestruct() override;

	/** Called after the menu opens, closes or changes page, once the widget shows it. Implement it for styling or animation. */
	UFUNCTION(BlueprintImplementableEvent, Category="Game Menu")
	void OnGameMenuChanged(bool bIsOpen, ERafGameMenuPage Page);

private:

	/** Shows or hides the menu and its pages */
	UFUNCTION()
	void HandleGameMenuChanged(bool bIsOpen, ERafGameMenuPage Page);

	/** Closes the menu */
	UFUNCTION()
	void HandleResumeClicked();

	/** Opens the settings page */
	UFUNCTION()
	void HandleSettingsClicked();

	/** Asks whether to leave the session */
	UFUNCTION()
	void HandleLeaveClicked();

	/** Asks whether to quit the game */
	UFUNCTION()
	void HandleQuitClicked();

	/** Goes from a page back to the buttons */
	UFUNCTION()
	void HandleBackClicked();

	/** Leaves the session or quits the game */
	UFUNCTION()
	void HandleConfirmClicked();

	/** Returns true while this player hosts and other players are connected, so leaving or quitting ends their game too */
	bool IsHostingOthers() const;

	/** Lets the menu leave the settings page now, or once the settings screen has asked about unapplied changes */
	bool CanLeaveSettingsPage(bool bBack);

	/** Lets the menu make the change it held back for the settings screen */
	void HandleSettingsLeaveAllowed();

	/** Game menu the widget follows */
	TWeakObjectPtr<URafGameMenuComponent> GameMenu;

	/** True while the settings page shows */
	bool bSettingsPageShown = false;
};
