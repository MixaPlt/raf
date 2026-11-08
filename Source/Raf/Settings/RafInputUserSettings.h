#pragma once

#include "CoreMinimal.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "RafInputUserSettings.generated.h"

class ULocalPlayer;

/** Which look controls a setting is for */
UENUM(BlueprintType)
enum class ERafLookInputDevice : uint8
{
	/** Mouse look (IA_MouseLook) */
	Mouse,

	/** Gamepad stick look (IA_Look) */
	Gamepad
};

/** The look settings the settings screen edits, as one set it can hold unapplied */
struct FRafLookSettings
{
	/** Multiplies mouse look; 1 is the project's own speed */
	float MouseSensitivity = 1.f;

	/** Flips mouse look up and down */
	bool bInvertMouseY = false;

	/** Multiplies gamepad look; 1 is the project's own speed */
	float GamepadLookSensitivity = 1.f;

	/** Flips gamepad look up and down */
	bool bInvertGamepadY = false;

	bool operator==(const FRafLookSettings& Other) const
	{
		// slider values snap to a step, so tiny float differences don't count as changes
		return FMath::IsNearlyEqual(MouseSensitivity, Other.MouseSensitivity, 1.e-3f) && bInvertMouseY == Other.bInvertMouseY
			&& FMath::IsNearlyEqual(GamepadLookSensitivity, Other.GamepadLookSensitivity, 1.e-3f) && bInvertGamepadY == Other.bInvertGamepadY;
	}

	bool operator!=(const FRafLookSettings& Other) const { return !(*this == Other); }
};

/**
 *  A player's control settings: Enhanced Input's key bindings plus look sensitivity and invert Y. Enhanced Input
 *  creates one per local player because Config/DefaultInput.ini names this class as UserSettingsClass, and saves it
 *  to the SaveGame slot "EnhancedInputUserSettings" (Saved/SaveGames). URafLookSettingsModifier applies the look
 *  settings, on IA_MouseLook and IA_Look.
 */
UCLASS()
class URafInputUserSettings : public UEnhancedInputUserSettings
{
	GENERATED_BODY()

public:

	/** Returns the local player's settings, or null when Enhanced Input's user settings are off or use another class */
	static URafInputUserSettings* Get(const ULocalPlayer* LocalPlayer);

	/** Returns the look settings */
	FRafLookSettings GetLookSettings() const;

	/** Stores new look settings. They take effect at once; save with SaveSettings or AsyncSaveSettings. */
	void SetLookSettings(const FRafLookSettings& Settings);

	/** Returns the look multiplier for Device */
	float GetLookSensitivity(ERafLookInputDevice Device) const;

	/** Returns true when Device's look is flipped up and down */
	bool IsLookYInverted(ERafLookInputDevice Device) const;

protected:

	/** Multiplies mouse look; 1 is the project's own speed */
	UPROPERTY(SaveGame)
	float MouseSensitivity = 1.f;

	/** Flips mouse look up and down */
	UPROPERTY(SaveGame)
	bool bInvertMouseY = false;

	/** Multiplies gamepad look; 1 is the project's own speed */
	UPROPERTY(SaveGame)
	float GamepadLookSensitivity = 1.f;

	/** Flips gamepad look up and down */
	UPROPERTY(SaveGame)
	bool bInvertGamepadY = false;
};
