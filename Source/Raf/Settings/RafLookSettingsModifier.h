#pragma once

#include "CoreMinimal.h"
#include "InputModifiers.h"
#include "RafInputUserSettings.h"
#include "RafLookSettingsModifier.generated.h"

/**
 *  Applies the player's look settings to a look action: multiplies it by the sensitivity and flips Y when the player
 *  inverted it. Reads URafInputUserSettings from the local player whose input it modifies, so each player's own
 *  settings apply and changes take effect at once.
 *
 *  Add it to the look Input Actions' Modifiers: IA_MouseLook with Device Mouse, IA_Look with Device Gamepad.
 */
UCLASS(NotBlueprintable, meta=(DisplayName="Raf Look Settings"))
class URafLookSettingsModifier : public UInputModifier
{
	GENERATED_BODY()

public:

	/** Whose settings apply: the mouse's or the gamepad's sensitivity and invert Y. EditAnywhere: modifiers inline in an asset count as templates, which hide instance-only properties. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings")
	ERafLookInputDevice Device = ERafLookInputDevice::Mouse;

protected:

	/** Scales the look value and flips its Y */
	virtual FInputActionValue ModifyRaw_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue CurrentValue, float DeltaTime) override;
};
