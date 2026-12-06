#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "RafSaveEditorSettings.generated.h"

/**
 *  This PC's world save settings for Play In Editor, in Editor Preferences > General > Raf Save.
 *  Saved per user (EditorPerProjectUserSettings), so they're never committed.
 */
UCLASS(Config=EditorPerProjectUserSettings, meta=(DisplayName="Raf Save"))
class URafSaveEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:

	/**
	 *  Continues each map's own world when PIE plays the map directly rather than through the main menu: stop and
	 *  play again, and you're where you left off. Turn it off for fresh plays, for example while tuning a level.
	 */
	UPROPERTY(Config, EditAnywhere, Category="Play In Editor")
	bool bSaveInPIE = true;

	/** Name of the worlds PIE plays, one per map: PIE plays the world PIE_Lvl_ThirdPerson in Lvl_ThirdPerson, and so on */
	UPROPERTY(Config, EditAnywhere, Category="Play In Editor", meta=(EditCondition="bSaveInPIE"))
	FString PIEWorld = TEXT("PIE");

	/** Returns the name of the world PIE plays in a map, from the map's short name */
	FString GetPIEWorldName(const FString& MapShortName) const
	{
		return FString::Printf(TEXT("%s_%s"), *PIEWorld.TrimStartAndEnd(), *MapShortName);
	}
};
