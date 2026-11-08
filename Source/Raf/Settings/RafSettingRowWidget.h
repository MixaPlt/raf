#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RafSettingRowWidget.generated.h"

class UCheckBox;
class UComboBoxString;
class USlider;
class UTextBlock;
class URafSettingRowWidget;

/** What a settings row shows */
UENUM(BlueprintType)
enum class ERafSettingRowKind : uint8
{
	/** A section title: just the label */
	Header,

	/** A list to pick from */
	Options,

	/** A slider with its value next to it */
	Slider,

	/** A checkbox */
	Toggle
};

/** Reports a value the player picked: an option index, a slider value, or 0 or 1 for a toggle */
DECLARE_DELEGATE_TwoParams(FRafSettingRowChanged, URafSettingRowWidget* /*Row*/, float /*Value*/);

/**
 *  One row of the settings screen: a label and one control. URafSettingsWidget creates the rows and sets each one up
 *  as a header, an options list, a slider or a toggle, and the row shows only the parts its kind uses.
 *
 *  Make a Widget Blueprint from it with a TextBlock named Label, plus any of: a ComboBoxString named ValueCombo, a
 *  Slider named ValueSlider with a TextBlock named ValueText, and a CheckBox named ValueCheck. A Blueprint with only a
 *  Label works as a header row.
 */
UCLASS(abstract)
class URafSettingRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	/** Called when the player picks a value. Values the screen shows don't call it. */
	FRafSettingRowChanged OnValueChanged;

	/** The screen's id for the setting this row edits */
	int32 SettingId = INDEX_NONE;

	/** Makes this a section title */
	void SetupHeader(const FText& Title);

	/** Makes this an options row; ShowOptions fills the list */
	void SetupOptions(const FText& InLabel);

	/** Makes this a slider row from Min to Max, snapping to Step */
	void SetupSlider(const FText& InLabel, float Min, float Max, float Step);

	/** Makes this a checkbox row */
	void SetupToggle(const FText& InLabel);

	/** Shows Options with one selected, without reporting a change. Rebuilds the list only when it changed. */
	void ShowOptions(const TArray<FText>& Options, int32 SelectedIndex);

	/** Moves the slider to Value and shows ValueLabel next to it, without reporting a change */
	void ShowSliderValue(float Value, const FText& ValueLabel);

	/** Ticks or clears the checkbox, without reporting a change */
	void ShowToggle(bool bIsOn);

	/** Greys out the control for a setting that doesn't apply right now, such as resolution while borderless */
	void SetControlEnabled(bool bEnabled);

	/** Returns what the row shows */
	ERafSettingRowKind GetKind() const { return Kind; }

protected:

	/** Name of the setting, or the section title */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidget))
	TObjectPtr<UTextBlock> Label;

	/** Options to pick from */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UComboBoxString> ValueCombo;

	/** Slider for number settings */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<USlider> ValueSlider;

	/** The slider's value as text */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> ValueText;

	/** Checkbox for on/off settings */
	UPROPERTY(BlueprintReadOnly, Category="Settings", meta=(BindWidgetOptional))
	TObjectPtr<UCheckBox> ValueCheck;

	/** Binds the controls' events */
	virtual void NativeOnInitialized() override;

	/** Called after the screen sets the row up. Implement it to style rows by kind. */
	UFUNCTION(BlueprintImplementableEvent, Category="Settings")
	void OnRowSetUp(ERafSettingRowKind RowKind);

private:

	/** Reports an option the player picked */
	UFUNCTION()
	void HandleComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType);

	/** Reports a slider value the player dragged to, snapped to the step */
	UFUNCTION()
	void HandleSliderChanged(float Value);

	/** Reports a checkbox the player clicked */
	UFUNCTION()
	void HandleCheckChanged(bool bIsChecked);

	/** Shows the label and the control for NewKind, hiding the others */
	void SetKind(ERafSettingRowKind NewKind, const FText& InLabel);

	/** What the row shows */
	ERafSettingRowKind Kind = ERafSettingRowKind::Header;

	/** Slider range start and step, for snapping */
	float SliderMin = 0.f;
	float SliderStep = 0.f;

	/** Options in the combo box, to rebuild it only when they change */
	TArray<FString> ShownOptions;

	/** True while the row shows a value, so the controls' change events don't report it */
	bool bShowingValue = false;
};
