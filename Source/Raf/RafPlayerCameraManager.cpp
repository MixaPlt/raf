#include "RafPlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "RafGameUserSettings.h"

void ARafPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	// servers keep camera managers for remote players too, and only the local view uses this PC's setting
	if (!PCOwner || !PCOwner->IsLocalController() || ReferenceFieldOfView <= 0.f)
	{
		return;
	}

	// each update starts from the camera's own FOV, so this scales once per frame rather than compounding
	if (const URafGameUserSettings* const Settings = URafGameUserSettings::Get())
	{
		OutVT.POV.FOV = FMath::Clamp(OutVT.POV.FOV * Settings->GetFieldOfView() / ReferenceFieldOfView, 5.f, 170.f);
	}
}
