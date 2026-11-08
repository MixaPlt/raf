#include "RafKeyBindingRowWidget.h"
#include "Components/InputKeySelector.h"
#include "Components/TextBlock.h"

void URafKeyBindingRowWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	ConfigureSelector(PrimaryKey);
	ConfigureSelector(SecondaryKey);

	if (PrimaryKey)
	{
		PrimaryKey->OnKeySelected.AddUniqueDynamic(this, &URafKeyBindingRowWidget::HandlePrimaryKeySelected);
	}

	if (SecondaryKey)
	{
		SecondaryKey->OnKeySelected.AddUniqueDynamic(this, &URafKeyBindingRowWidget::HandleSecondaryKeySelected);
	}
}

void URafKeyBindingRowWidget::Setup(FName InMappingName, const FText& DisplayName)
{
	MappingName = InMappingName;

	if (Label)
	{
		Label->SetText(DisplayName);
	}
}

void URafKeyBindingRowWidget::ShowKeys(const FKey& FirstSlotKey, const FKey& SecondSlotKey)
{
	TGuardValue<bool> ShowingKeys(bShowingKeys, true);

	// setting a selector's key fires its OnKeySelected, which the guard ignores
	if (PrimaryKey && PrimaryKey->GetSelectedKey().Key != FirstSlotKey)
	{
		PrimaryKey->SetSelectedKey(FInputChord(FirstSlotKey));
	}

	if (SecondaryKey && SecondaryKey->GetSelectedKey().Key != SecondSlotKey)
	{
		SecondaryKey->SetSelectedKey(FInputChord(SecondSlotKey));
	}
}

bool URafKeyBindingRowWidget::IsSelectingKey() const
{
	return (PrimaryKey && PrimaryKey->GetIsSelectingKey()) || (SecondaryKey && SecondaryKey->GetIsSelectingKey());
}

void URafKeyBindingRowWidget::HandlePrimaryKeySelected(FInputChord SelectedKey)
{
	if (!bShowingKeys)
	{
		OnKeyChosen.ExecuteIfBound(this, EPlayerMappableKeySlot::First, SelectedKey.Key);
	}
}

void URafKeyBindingRowWidget::HandleSecondaryKeySelected(FInputChord SelectedKey)
{
	if (!bShowingKeys)
	{
		OnKeyChosen.ExecuteIfBound(this, EPlayerMappableKeySlot::Second, SelectedKey.Key);
	}
}

void URafKeyBindingRowWidget::ConfigureSelector(UInputKeySelector* Selector)
{
	if (Selector)
	{
		// gamepad bindings aren't rebindable yet, and Enhanced Input's player mappings hold plain keys, not combinations
		Selector->SetAllowGamepadKeys(false);
		Selector->SetAllowModifierKeys(false);
	}
}
