#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Framework/Commands/InputChord.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "RafKeyBindingRowWidget.generated.h"

class UInputKeySelector;
class UTextBlock;
class URafKeyBindingRowWidget;

/** Reports a key the player picked for one of a row's slots; EKeys::Invalid when they cleared it */
DECLARE_DELEGATE_ThreeParams(FRafKeyBindingChosen, URafKeyBindingRowWidget* /*Row*/, EPlayerMappableKeySlot /*Slot*/, const FKey& /*Key*/);

/**
 *  One key binding on the settings screen: an action's name and the keyboard or mouse keys in its first two slots.
 *  Clicking a key starts a capture, the next key or mouse button pressed over it becomes the binding, and Esc cancels.
 *  Right-clicking a key clears it. URafSettingsWidget decides what a picked key does (it may unbind it elsewhere).
 *
 *  Make a Widget Blueprint from it with a TextBlock named Label and an Input Key Selector named PrimaryKey, plus
 *  optionally one named SecondaryKey. The row turns off gamepad keys and key combinations on them.
 */
UCLASS(abstract)
class URafKeyBindingRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Called when the player picks or clears a key. Keys the screen shows don't call it. */
	FRafKeyBindingChosen OnKeyChosen;

	/** Sets the mapping the row edits and the name it shows */
	void Setup(FName InMappingName, const FText& DisplayName);

	/** Shows the keys in the two slots, without reporting a change. EKeys::Invalid shows as unbound. */
	void ShowKeys(const FKey& FirstSlotKey, const FKey& SecondSlotKey);

	/** Returns the player mappable name of the mapping the row edits */
	FName GetMappingName() const { return MappingName; }

	/** Returns true while one of the row's key selectors waits for a key */
	bool IsSelectingKey() const;

protected:

	/** The action's name */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UTextBlock> Label;

	/** Key in the first slot */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UInputKeySelector> PrimaryKey;

	/** Key in the second slot */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UInputKeySelector> SecondaryKey;

	/** Configures the key selectors and binds their events */
	virtual void NativeOnInitialized() override;

private:

	/** Reports a key picked for the first slot */
	UFUNCTION()
	void HandlePrimaryKeySelected(FInputChord SelectedKey);

	/** Reports a key picked for the second slot */
	UFUNCTION()
	void HandleSecondaryKeySelected(FInputChord SelectedKey);

	/** Sets up one key selector for keyboard and mouse keys */
	static void ConfigureSelector(UInputKeySelector* Selector);

	/** Player mappable name of the mapping the row edits */
	FName MappingName;

	/** True while the row shows keys, so the selectors' events don't report them */
	bool bShowingKeys = false;
};
