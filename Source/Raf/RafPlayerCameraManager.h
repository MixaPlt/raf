#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "RafPlayerCameraManager.generated.h"

/**
 *  Camera manager for Raf's players. Applies the field of view setting (URafGameUserSettings) to whatever camera the
 *  local player views through: the character's follow camera today, a vehicle seat's camera later. It scales the
 *  camera's own FOV, so a camera at the reference FOV shows exactly the player's choice and a zoomed camera stays
 *  zoomed. ARafPlayerController uses it by default.
 */
UCLASS()
class ARafPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:

	/** Camera FOV that the field of view setting stands for. A camera with this FOV shows the player's setting; others keep their ratio to it. */
	UPROPERTY(EditAnywhere, Category="Settings", meta=(Units="Degrees", ClampMin="5", ClampMax="170"))
	float ReferenceFieldOfView = 90.f;

protected:

	/** Computes the view as usual, then applies the field of view setting for the local player */
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
};
