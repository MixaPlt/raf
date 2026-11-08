#include "RafLookSettingsModifier.h"
#include "EnhancedPlayerInput.h"

FInputActionValue URafLookSettingsModifier::ModifyRaw_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue CurrentValue, float DeltaTime)
{
	const URafInputUserSettings* const Settings = URafInputUserSettings::Get(PlayerInput ? PlayerInput->GetOwningLocalPlayer() : nullptr);
	if (!Settings || CurrentValue.GetValueType() == EInputActionValueType::Boolean)
	{
		return CurrentValue;
	}

	const float Sensitivity = Settings->GetLookSensitivity(Device);
	FVector Value = CurrentValue.Get<FVector>();
	Value.X *= Sensitivity;
	Value.Y *= Settings->IsLookYInverted(Device) ? -Sensitivity : Sensitivity;

	return FInputActionValue(CurrentValue.GetValueType(), Value);
}
