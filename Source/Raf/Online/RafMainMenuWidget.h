#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafMainMenuWidget.generated.h"

class UButton;
class UTextBlock;
class UWidget;
class URafSessionSubsystem;
class URafSettingsWidget;

/**
 *  Main menu: Host starts a game that Steam friends can join, Settings opens the settings screen, and Quit closes the game.
 *  Players join friends through the Steam overlay, not through this menu.
 *
 *  Make a Widget Blueprint from it with Buttons named HostButton and QuitButton, and optionally a TextBlock named StatusText
 *  that shows what's happening or why the last game ended. Host is disabled while a game is being created, joined or loaded.
 *  For settings, add a SettingsButton and a SettingsPanel holding a URafSettingsWidget named SettingsScreen and a
 *  SettingsBackButton. The panel shows over the menu; Back and Esc close it, asking first about unapplied changes.
 */
UCLASS(abstract)
class URafMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

protected:

	/** Hosts a game that friends can join */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidget))
	TObjectPtr<UButton> HostButton;

	/** Quits the game */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidget))
	TObjectPtr<UButton> QuitButton;

	/** Optional text that shows what's happening or why the last game ended, for example "Lost connection to the host." */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	/** Optional: opens the settings panel */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	/** Optional: holds the settings screen, hidden until Settings is pressed */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> SettingsPanel;

	/** Optional: the settings screen inside SettingsPanel */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<URafSettingsWidget> SettingsScreen;

	/** Optional: closes the settings panel */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UButton> SettingsBackButton;

	/** Binds the buttons and starts following the session status */
	virtual void NativeConstruct() override;

	/** Stops following the session status */
	virtual void NativeDestruct() override;

	/** Esc closes the settings panel, as Back does */
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** Called whenever the session status changes. bBusy is true while a game is being created, joined or loaded. Implement it for styling or animation. */
	UFUNCTION(BlueprintImplementableEvent, Category="Menu")
	void OnSessionStatusChanged(bool bBusy, const FText& Status);

private:

	/** Starts hosting */
	UFUNCTION()
	void HandleHostClicked();

	/** Quits the game */
	UFUNCTION()
	void HandleQuitClicked();

	/** Updates the Host button and the status text */
	UFUNCTION()
	void HandleStatusChanged();

	/** Shows the settings panel */
	UFUNCTION()
	void HandleSettingsClicked();

	/** Closes the settings panel, asking first about unapplied changes */
	UFUNCTION()
	void HandleSettingsBackClicked();

	/** Hides the settings panel and gives the menu back its keyboard focus */
	void HideSettings();

	/** Returns true while the settings panel shows */
	bool IsShowingSettings() const;

	/** Returns the game instance's session subsystem */
	URafSessionSubsystem* GetSessionSubsystem() const;
};
