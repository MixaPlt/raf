#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafGameUserSettings.h"
#include "RafInputUserSettings.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "RafSettingsWidget.generated.h"

class UButton;
class UEnhancedInputUserSettings;
class UPanelWidget;
class UTextBlock;
class UWidgetSwitcher;
class URafKeyBindingRowWidget;
class URafSettingRowWidget;

/** One key slot on the screen: a player mappable name and a slot */
struct FRafKeySlot
{
	/** Player mappable name, such as Jump or MoveForward */
	FName MappingName;

	/** First or second key */
	EPlayerMappableKeySlot Slot = EPlayerMappableKeySlot::First;

	bool operator==(const FRafKeySlot& Other) const { return MappingName == Other.MappingName && Slot == Other.Slot; }

	friend uint32 GetTypeHash(const FRafKeySlot& KeySlot)
	{
		return HashCombine(GetTypeHash(KeySlot.MappingName), static_cast<uint32>(KeySlot.Slot));
	}
};

/** A rebindable action as the screen lists it */
struct FRafKeyBindingInfo
{
	/** Player mappable name */
	FName MappingName;

	/** Name shown on the row, from the mapping's Player Mappable Key Settings */
	FText DisplayName;

	/** Section the row goes under, from the same settings */
	FText Category;

	/** Default keys of the first and second slots; EKeys::Invalid where the mapping context has none */
	FKey DefaultKeys[2];
};

/**
 *  The settings screen: graphics and controls on two tabs. Changes wait until Apply, Revert drops them, and Reset to
 *  Defaults loads the defaults of the tab that shows (still waiting for Apply). After a window mode or resolution
 *  change, the screen asks whether to keep it and reverts after DisplayConfirmSeconds without an answer.
 *
 *  Graphics live in URafGameUserSettings (per PC), controls in the local player's URafInputUserSettings: look
 *  settings plus Enhanced Input key bindings, for every mapping marked player mappable in a registered mapping context.
 *
 *  Hosts (the in-game menu and the main menu) call BeginEditing when they show the screen, and RequestLeave before
 *  they hide it, so the player is asked about unapplied changes.
 *
 *  Make a Widget Blueprint from it with: Buttons GraphicsTabButton, ControlsTabButton, ApplyButton, RevertButton and
 *  ResetButton; a WidgetSwitcher TabSwitcher whose pages hold the panels GraphicsList and ControlsList (vertical boxes
 *  in scroll boxes); a LeavePrompt widget with LeaveApplyButton, LeaveDiscardButton and LeaveCancelButton; and a
 *  DisplayPrompt widget with a TextBlock DisplayPromptText and Buttons DisplayKeepButton and DisplayRevertButton.
 *  Optional: an AutoDetectButton (graphics tab only) and a NoticeText. Set the three row classes.
 */
UCLASS(abstract)
class URafSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Row Blueprint for options, sliders and checkboxes */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Rows")
	TSubclassOf<URafSettingRowWidget> SettingRowClass;

	/** Row Blueprint for section titles: a URafSettingRowWidget Blueprint with only a Label */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Rows")
	TSubclassOf<URafSettingRowWidget> HeaderRowClass;

	/** Row Blueprint for key bindings */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Rows")
	TSubclassOf<URafKeyBindingRowWidget> KeyBindingRowClass;

	/** Frame rate limits offered, in frames per second. 0 is Unlimited. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics")
	TArray<int32> FrameRateLimits = { 0, 30, 60, 90, 120, 144, 165, 240 };

	/** Render scales offered, in percent of the screen resolution. 0 is Auto: the project's default screen percentage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics")
	TArray<int32> RenderScales = { 0, 50, 60, 70, 80, 90, 100 };

	/** Anti-aliasing methods offered. Leave out MSAA: it needs forward shading, which Raf doesn't use. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics")
	TArray<TEnumAsByte<EAntiAliasingMethod>> AntiAliasingMethods = { AAM_None, AAM_FXAA, AAM_SMAA, AAM_TemporalAA, AAM_TSR };

	/** Smallest field of view on the slider */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics", meta=(Units="Degrees", ClampMin="30", ClampMax="150"))
	float MinFieldOfView = 70.f;

	/** Largest field of view on the slider */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics", meta=(Units="Degrees", ClampMin="30", ClampMax="150"))
	float MaxFieldOfView = 110.f;

	/** Display gamma at brightness 0. The engine's default gamma (2.2) should sit between the two ends. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics", meta=(ClampMin="0.5", ClampMax="5"))
	float MinBrightnessGamma = 1.7f;

	/** Display gamma at brightness 100 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics", meta=(ClampMin="0.5", ClampMax="5"))
	float MaxBrightnessGamma = 2.7f;

	/** Seconds the player has to keep a new window mode or resolution before it reverts */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Graphics", meta=(Units="Seconds", ClampMin="3", ClampMax="60"))
	float DisplayConfirmSeconds = 15.f;

	/** Smallest look sensitivity on the sliders, as a multiplier on the project's look speed */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Controls", meta=(ClampMin="0.01", ClampMax="10"))
	float MinLookSensitivity = 0.1f;

	/** Largest look sensitivity on the sliders */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Controls", meta=(ClampMin="0.01", ClampMax="20"))
	float MaxLookSensitivity = 3.f;

	/** Order of the key binding rows, by player mappable name. Mappings not listed follow in name order. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Controls")
	TArray<FName> KeyBindingOrder = { TEXT("MoveForward"), TEXT("MoveBackward"), TEXT("MoveLeft"), TEXT("MoveRight"), TEXT("Jump"), TEXT("Crouch"), TEXT("Interact"), TEXT("Inventory") };

	/** Question shown after a window mode or resolution change. {Seconds} is the time left. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Text")
	FText DisplayConfirmFormat = NSLOCTEXT("RafSettings", "DisplayConfirm", "Keep these display settings?\nReverting in {Seconds} s.");

	/** Note shown when a key moves from another action. {Key} is the key, {Action} the action that lost it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Text")
	FText KeyUnboundFormat = NSLOCTEXT("RafSettings", "KeyUnbound", "{Key} was unbound from {Action}.");

	/** Note shown in the editor after a window mode or resolution change */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Text")
	FText EditorDisplayNote = NSLOCTEXT("RafSettings", "EditorDisplayNote", "Window mode and resolution are saved, but they only change in Standalone and packaged games.");

	/** Note shown after Auto-Detect */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Settings|Text")
	FText AutoDetectNote = NSLOCTEXT("RafSettings", "AutoDetectNote", "Recommended quality loaded. Apply to use it.");

	/** Loads the current settings into the screen, dropping unapplied changes. Hosts call it whenever they show the screen. */
	UFUNCTION(BlueprintCallable, Category="Settings")
	void BeginEditing();

	/** Returns true while the screen holds changes that Apply hasn't applied */
	UFUNCTION(BlueprintPure, Category="Settings")
	bool HasUnappliedChanges() const;

	/**
	 *  Hosts call this before they hide the screen. Returns true when it may go now. Otherwise the screen first deals
	 *  with what's open on it: a pending display confirmation reverts, and unapplied changes bring up the leave question.
	 *  The screen calls OnLeave once the player has answered it, and never if they cancel.
	 *
	 *  bBack is true for Esc and Back buttons. They back out one layer: they close an open question instead of leaving.
	 */
	bool RequestLeave(bool bBack, FSimpleDelegate OnLeave);

protected:

	/** Shows the graphics tab */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> GraphicsTabButton;

	/** Shows the controls tab */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> ControlsTabButton;

	/** Holds the tabs' pages: graphics first, controls second */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UWidgetSwitcher> TabSwitcher;

	/** Panel the graphics rows go in */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UPanelWidget> GraphicsList;

	/** Panel the control rows go in */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UPanelWidget> ControlsList;

	/** Applies the changes */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> ApplyButton;

	/** Drops the changes */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> RevertButton;

	/** Loads the defaults of the tab that shows, without applying them */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> ResetButton;

	/** Loads the quality the hardware benchmark recommends, without applying it. Shown on the graphics tab only. */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UButton> AutoDetectButton;

	/** One-line notes, such as which action lost a key */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;

	/** Question shown when the player leaves with unapplied changes */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UWidget> LeavePrompt;

	/** Applies the changes, then leaves */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> LeaveApplyButton;

	/** Drops the changes, then leaves */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> LeaveDiscardButton;

	/** Stays on the screen */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> LeaveCancelButton;

	/** Question shown after a window mode or resolution change */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UWidget> DisplayPrompt;

	/** The question and the seconds left */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UTextBlock> DisplayPromptText;

	/** Keeps the new display settings */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> DisplayKeepButton;

	/** Goes back to the previous display settings */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UButton> DisplayRevertButton;

	/** Lays out sample rows in the designer */
	virtual void NativePreConstruct() override;

	/** Binds the buttons and builds the rows */
	virtual void NativeOnInitialized() override;

	/** Loads the current settings */
	virtual void NativeConstruct() override;

	/** Reverts an unanswered display change and stops its countdown */
	virtual void NativeDestruct() override;

	/** Called after the tab changes: 0 graphics, 1 controls. Implement it for tab styling. */
	UFUNCTION(BlueprintImplementableEvent, Category="Settings")
	void OnTabChanged(int32 TabIndex);

	/** Called after Apply, once the settings are applied and saved. Implement it for feedback. */
	UFUNCTION(BlueprintImplementableEvent, Category="Settings")
	void OnSettingsApplied();

private:

	/** Shows the graphics tab */
	UFUNCTION()
	void HandleGraphicsTabClicked();

	/** Shows the controls tab */
	UFUNCTION()
	void HandleControlsTabClicked();

	/** Applies the changes */
	UFUNCTION()
	void HandleApplyClicked();

	/** Drops the changes */
	UFUNCTION()
	void HandleRevertClicked();

	/** Loads the shown tab's defaults */
	UFUNCTION()
	void HandleResetClicked();

	/** Loads the benchmark's recommendation */
	UFUNCTION()
	void HandleAutoDetectClicked();

	/** Applies, then leaves */
	UFUNCTION()
	void HandleLeaveApplyClicked();

	/** Drops the changes, then leaves */
	UFUNCTION()
	void HandleLeaveDiscardClicked();

	/** Closes the leave question */
	UFUNCTION()
	void HandleLeaveCancelClicked();

	/** Keeps the new display settings */
	UFUNCTION()
	void HandleDisplayKeepClicked();

	/** Reverts the display settings */
	UFUNCTION()
	void HandleDisplayRevertClicked();

	/** Counts the display confirmation down, reverting at zero */
	void TickDisplayConfirmation();

	/** Stores a value the player picked on a row */
	void HandleRowValueChanged(URafSettingRowWidget* Row, float Value);

	/** Stores a key the player picked, unbinding it from any other slot */
	void HandleKeyChosen(URafKeyBindingRowWidget* Row, EPlayerMappableKeySlot KeySlot, const FKey& Key);

	/** Creates the graphics and look rows */
	void BuildRows();

	/** Creates a row of SettingRowClass (or HeaderRowClass) in Panel */
	URafSettingRowWidget* AddRow(UPanelWidget* Panel, TSubclassOf<URafSettingRowWidget> RowClass, int32 SettingId);

	/** Adds a section title to Panel and returns it */
	UUserWidget* AddHeader(UPanelWidget* Panel, const FText& Title);

	/** Replaces the key binding rows with ones for the current key bindings */
	void RebuildKeyRows();

	/** Finds the local player's input settings */
	void FindInputSettings();

	/** Reads the applied settings from the settings objects, and drops pending changes */
	void LoadAppliedSettings();

	/** Reads the key bindings of the active key profile into AppliedKeys and KeyBindings */
	void LoadKeyBindings();

	/** Shows the pending values on every row, and enables Apply and Revert when something changed */
	void RefreshRows();

	/** Shows the pending value of one graphics or look row */
	void RefreshRow(URafSettingRowWidget* Row);

	/** Applies and saves the pending changes */
	void ApplyChanges();

	/** Drops the pending changes */
	void RevertChanges();

	/** Shows tab 0 (graphics) or 1 (controls) */
	void ShowTab(int32 TabIndex);

	/** Shows or hides the leave question */
	void SetLeavePromptShown(bool bShown);

	/** Starts the countdown that reverts a new window mode or resolution */
	void StartDisplayConfirmation();

	/** Keeps the new window mode and resolution */
	void KeepDisplay();

	/** Goes back to the window mode and resolution from before the last Apply */
	void RevertDisplay();

	/** Hides the display question and stops its countdown */
	void StopDisplayConfirmation();

	/** Calls the host's OnLeave from the last RequestLeave, once */
	void FinishPendingLeave();

	/** Ends a key capture in progress */
	void EndKeyCapture();

	/** Shows a note under the lists, or hides it when Note is empty */
	void ShowNotice(const FText& Note);

	/** Returns the resolutions offered for Mode, including Current */
	TArray<FIntPoint> GetResolutionOptions(EWindowMode::Type Mode, FIntPoint Current) const;

	/** Returns the resolution to switch to when the window mode changes to Mode */
	FIntPoint PickResolutionFor(EWindowMode::Type Mode, FIntPoint Current) const;

	/** Returns the brightness slider value (0 to 100) for a display gamma, and back */
	float BrightnessFromGamma(float Gamma) const;
	float GammaFromBrightness(float Brightness) const;

	/** Returns the display name of a key binding row */
	FText GetKeyBindingName(FName MappingName) const;

	/** Graphics and look rows */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URafSettingRowWidget>> SettingRows;

	/** Key binding rows */
	UPROPERTY(Transient)
	TArray<TObjectPtr<URafKeyBindingRowWidget>> KeyRows;

	/** Key binding rows and their section titles, removed when the rows are rebuilt */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UUserWidget>> KeyRowWidgets;

	/** The local player's key bindings */
	TWeakObjectPtr<UEnhancedInputUserSettings> InputSettings;

	/** Graphics as applied, and as edited */
	FRafGraphicsSettings AppliedGraphics;
	FRafGraphicsSettings PendingGraphics;

	/** Look settings as applied, and as edited */
	FRafLookSettings AppliedLook;
	FRafLookSettings PendingLook;

	/** Key per slot as applied, and as edited. EKeys::Invalid is an unbound slot. */
	TMap<FRafKeySlot, FKey> AppliedKeys;
	TMap<FRafKeySlot, FKey> PendingKeys;

	/** Rebindable actions, in row order */
	TArray<FRafKeyBindingInfo> KeyBindings;

	/** Options the option rows show, so a picked index maps back to a value */
	TArray<FIntPoint> ShownResolutions;
	TArray<float> ShownFrameRateLimits;
	TArray<float> ShownRenderScales;
	TArray<EAntiAliasingMethod> ShownAntiAliasingMethods;

	/** Tab that shows: 0 graphics, 1 controls */
	int32 CurrentTab = 0;

	/** The host's OnLeave, called once the player answers the leave question */
	FSimpleDelegate PendingLeave;

	/** Ticks the display confirmation once a second */
	FTimerHandle DisplayConfirmTimer;

	/** Seconds until the display change reverts */
	int32 DisplaySecondsLeft = 0;

	/** True while the display question shows */
	bool bDisplayPromptShown = false;

	/** True while the leave question shows */
	bool bLeavePromptShown = false;
};
