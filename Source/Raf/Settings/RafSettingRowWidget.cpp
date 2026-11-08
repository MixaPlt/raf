#include "RafSettingRowWidget.h"
#include "Components/CheckBox.h"
#include "Components/ComboBoxString.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"

void URafSettingRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (ValueCombo)
	{
		ValueCombo->OnSelectionChanged.AddUniqueDynamic(this, &URafSettingRowWidget::HandleComboChanged);
	}

	if (ValueSlider)
	{
		ValueSlider->OnValueChanged.AddUniqueDynamic(this, &URafSettingRowWidget::HandleSliderChanged);
	}

	if (ValueCheck)
	{
		ValueCheck->OnCheckStateChanged.AddUniqueDynamic(this, &URafSettingRowWidget::HandleCheckChanged);
	}
}

void URafSettingRowWidget::SetupHeader(const FText& Title)
{
	SetKind(ERafSettingRowKind::Header, Title);
}

void URafSettingRowWidget::SetupOptions(const FText& InLabel)
{
	SetKind(ERafSettingRowKind::Options, InLabel);
}

void URafSettingRowWidget::SetupSlider(const FText& InLabel, float Min, float Max, float Step)
{
	SliderMin = Min;
	SliderStep = Step;

	if (ValueSlider)
	{
		TGuardValue<bool> ShowingValue(bShowingValue, true);
		ValueSlider->SetMinValue(Min);
		ValueSlider->SetMaxValue(Max);
		ValueSlider->SetStepSize(Step);
	}

	SetKind(ERafSettingRowKind::Slider, InLabel);
}

void URafSettingRowWidget::SetupToggle(const FText& InLabel)
{
	SetKind(ERafSettingRowKind::Toggle, InLabel);
}

void URafSettingRowWidget::ShowOptions(const TArray<FText>& Options, int32 SelectedIndex)
{
	if (!ValueCombo)
	{
		return;
	}

	TGuardValue<bool> ShowingValue(bShowingValue, true);

	TArray<FString> NewOptions;
	NewOptions.Reserve(Options.Num());
	for (const FText& Option : Options)
	{
		NewOptions.Add(Option.ToString());
	}

	if (NewOptions != ShownOptions)
	{
		ValueCombo->ClearOptions();
		for (const FString& Option : NewOptions)
		{
			ValueCombo->AddOption(Option);
		}

		ShownOptions = MoveTemp(NewOptions);
	}

	if (!ShownOptions.IsValidIndex(SelectedIndex))
	{
		ValueCombo->ClearSelection();
	}
	else if (ValueCombo->GetSelectedIndex() != SelectedIndex)
	{
		ValueCombo->SetSelectedIndex(SelectedIndex);
	}
}

void URafSettingRowWidget::ShowSliderValue(float Value, const FText& ValueLabel)
{
	TGuardValue<bool> ShowingValue(bShowingValue, true);

	if (ValueSlider)
	{
		ValueSlider->SetValue(Value);
	}

	if (ValueText)
	{
		ValueText->SetText(ValueLabel);
	}
}

void URafSettingRowWidget::ShowToggle(bool bIsOn)
{
	TGuardValue<bool> ShowingValue(bShowingValue, true);

	if (ValueCheck)
	{
		ValueCheck->SetIsChecked(bIsOn);
	}
}

void URafSettingRowWidget::SetControlEnabled(bool bEnabled)
{
	if (ValueCombo)
	{
		ValueCombo->SetIsEnabled(bEnabled);
	}

	if (ValueSlider)
	{
		ValueSlider->SetIsEnabled(bEnabled);
	}

	if (ValueCheck)
	{
		ValueCheck->SetIsEnabled(bEnabled);
	}
}

void URafSettingRowWidget::HandleComboChanged(FString SelectedItem, ESelectInfo::Type SelectionType)
{
	if (bShowingValue || SelectionType == ESelectInfo::Direct || !ValueCombo)
	{
		return;
	}

	const int32 Index = ValueCombo->GetSelectedIndex();
	if (Index != INDEX_NONE)
	{
		OnValueChanged.ExecuteIfBound(this, static_cast<float>(Index));
	}
}

void URafSettingRowWidget::HandleSliderChanged(float Value)
{
	if (bShowingValue)
	{
		return;
	}

	// mouse drags move freely, so snap to the step the screen asked for
	const float Snapped = SliderStep > 0.f ? SliderMin + FMath::GridSnap(Value - SliderMin, SliderStep) : Value;
	OnValueChanged.ExecuteIfBound(this, Snapped);
}

void URafSettingRowWidget::HandleCheckChanged(bool bIsChecked)
{
	if (!bShowingValue)
	{
		OnValueChanged.ExecuteIfBound(this, bIsChecked ? 1.f : 0.f);
	}
}

void URafSettingRowWidget::SetKind(ERafSettingRowKind NewKind, const FText& InLabel)
{
	Kind = NewKind;

	if (Label)
	{
		Label->SetText(InLabel);
	}

	if (ValueCombo)
	{
		ValueCombo->SetVisibility(Kind == ERafSettingRowKind::Options ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (ValueSlider)
	{
		ValueSlider->SetVisibility(Kind == ERafSettingRowKind::Slider ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (ValueText)
	{
		ValueText->SetVisibility(Kind == ERafSettingRowKind::Slider ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (ValueCheck)
	{
		ValueCheck->SetVisibility(Kind == ERafSettingRowKind::Toggle ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	OnRowSetUp(Kind);
}
