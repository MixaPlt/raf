#include "RafInputUserSettings.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"

namespace RafInputUserSettingsPrivate
{
	/** Keeps a saved or typed-in multiplier usable: never zero, negative or absurd */
	float SanitizeSensitivity(float Sensitivity)
	{
		return FMath::IsFinite(Sensitivity) ? FMath::Clamp(Sensitivity, 0.01f, 20.f) : 1.f;
	}
}

URafInputUserSettings* URafInputUserSettings::Get(const ULocalPlayer* LocalPlayer)
{
	const UEnhancedInputLocalPlayerSubsystem* const Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return Subsystem ? Cast<URafInputUserSettings>(Subsystem->GetUserSettings()) : nullptr;
}

FRafLookSettings URafInputUserSettings::GetLookSettings() const
{
	FRafLookSettings Settings;
	Settings.MouseSensitivity = MouseSensitivity;
	Settings.bInvertMouseY = bInvertMouseY;
	Settings.GamepadLookSensitivity = GamepadLookSensitivity;
	Settings.bInvertGamepadY = bInvertGamepadY;
	return Settings;
}

void URafInputUserSettings::SetLookSettings(const FRafLookSettings& Settings)
{
	MouseSensitivity = RafInputUserSettingsPrivate::SanitizeSensitivity(Settings.MouseSensitivity);
	bInvertMouseY = Settings.bInvertMouseY;
	GamepadLookSensitivity = RafInputUserSettingsPrivate::SanitizeSensitivity(Settings.GamepadLookSensitivity);
	bInvertGamepadY = Settings.bInvertGamepadY;
}

float URafInputUserSettings::GetLookSensitivity(ERafLookInputDevice Device) const
{
	return RafInputUserSettingsPrivate::SanitizeSensitivity(Device == ERafLookInputDevice::Mouse ? MouseSensitivity : GamepadLookSensitivity);
}

bool URafInputUserSettings::IsLookYInverted(ERafLookInputDevice Device) const
{
	return Device == ERafLookInputDevice::Mouse ? bInvertMouseY : bInvertGamepadY;
}
