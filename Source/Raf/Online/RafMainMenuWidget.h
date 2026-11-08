#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafMainMenuWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UWidget;
class URafSessionSubsystem;
class URafSettingsWidget;
class URafWorldEntryWidget;

/**
 *  Main menu: Host starts a new world that Steam friends can join, Load lists the saved worlds to host one of them,
 *  Settings opens the settings screen, and Quit closes the game. Players join friends through the Steam overlay, not
 *  through this menu.
 *
 *  Make a Widget Blueprint from it with Buttons named HostButton and QuitButton, and optionally a TextBlock named StatusText
 *  that shows what's happening or why the last game ended. Host and Load are disabled while a game is being created,
 *  joined or loaded.
 *  For loading, add a LoadButton and a LoadPanel holding a panel named WorldList, which gets an entry per saved world,
 *  an optional NoWorldsText for when there are none, and a LoadBackButton.
 *  For settings, add a SettingsButton and a SettingsPanel holding a URafSettingsWidget named SettingsScreen and a
 *  SettingsBackButton. The panels show over the menu; Back and Esc close them, the settings asking first about
 *  unapplied changes.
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

	/** Optional: opens the load panel, which lists the saved worlds */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UButton> LoadButton;

	/** Optional: holds the list of saved worlds, hidden until Load is pressed */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> LoadPanel;

	/** Optional: the panel inside LoadPanel that gets an entry per saved world, most recently played first. Picking one hosts it. */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UPanelWidget> WorldList;

	/** Optional: shows inside LoadPanel instead of entries when there are no saved worlds */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UWidget> NoWorldsText;

	/** Optional: closes the load panel */
	UPROPERTY(BlueprintReadOnly, Category="Menu", meta=(BindWidgetOptional))
	TObjectPtr<UButton> LoadBackButton;

	/** Widget for each saved world in the load panel. Empty uses a plain button styled like HostButton. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Menu")
	TSubclassOf<URafWorldEntryWidget> WorldEntryClass;

	/** Binds the buttons and starts following the session status */
	virtual void NativeConstruct() override;

	/** Stops following the session status */
	virtual void NativeDestruct() override;

	/** Esc closes the load or settings panel, as Back does */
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

	/** Lists the saved worlds and shows the load panel */
	UFUNCTION()
	void HandleLoadClicked();

	/** Closes the load panel */
	UFUNCTION()
	void HandleLoadBackClicked();

	/** Hosts the world the player picked in the load panel */
	void HandleWorldPicked(const FString& WorldId);

	/** Fills WorldList with an entry per saved world */
	void RefreshWorldList();

	/** Hides the load panel and gives the menu back its keyboard focus */
	void HideLoad();

	/** Returns true while the load panel shows */
	bool IsShowingLoad() const;

	/** Returns the game instance's session subsystem */
	URafSessionSubsystem* GetSessionSubsystem() const;
};
