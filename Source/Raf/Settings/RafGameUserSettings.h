#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "Scalability.h"
#include "SceneUtils.h"
#include "RafGameUserSettings.generated.h"

/** Scalability groups the settings screen edits, as indexes into FRafGraphicsSettings::QualityLevels */
enum class ERafQualityGroup : uint8
{
	ViewDistance,
	Shadows,
	GlobalIllumination,
	Reflections,
	AntiAliasing,
	Textures,
	Effects,
	PostProcessing,
	Foliage,
	Shading,

	/** Not shown on the screen; the quality preset sets it along with the rest */
	Landscape,

	Count
};

/**
 *  Every graphics value the settings screen edits, as one set. The screen keeps an applied and a pending copy, and
 *  URafGameUserSettings reads and writes them, so changes wait for Apply.
 */
struct FRafGraphicsSettings
{
	/** Fullscreen, borderless (windowed fullscreen) or windowed */
	EWindowMode::Type WindowMode = EWindowMode::WindowedFullscreen;

	/** Game resolution in pixels. Borderless always uses the desktop's. */
	FIntPoint Resolution = FIntPoint::ZeroValue;

	/** Waits for the display's refresh */
	bool bVSync = false;

	/** Frames per second, or 0 for no limit */
	float FrameRateLimit = 0.f;

	/** Scalability level per ERafQualityGroup, from 0 (low) to 4 (cinematic) */
	TArray<int32> QualityLevels;

	/** Render scale in percent of the screen resolution, or 0 for the project's default screen percentage */
	float RenderScale = 0.f;

	/** Value for r.AntiAliasingMethod */
	TEnumAsByte<EAntiAliasingMethod> AntiAliasingMethod = AAM_None;

	/** Field of view in degrees, for a camera at ARafPlayerCameraManager's reference FOV */
	float FieldOfView = 90.f;

	/** Display gamma. Higher is brighter. */
	float DisplayGamma = 2.2f;

	FRafGraphicsSettings();

	bool operator==(const FRafGraphicsSettings& Other) const;
	bool operator!=(const FRafGraphicsSettings& Other) const { return !(*this == Other); }

	/** Returns the level every shown group has, or INDEX_NONE when they differ (a custom mix) */
	int32 GetPresetLevel() const;

	/** Sets every group, landscape included, to Level */
	void SetPresetLevel(int32 Level);
};

/** Broadcast after URafGameUserSettings applies its settings */
DECLARE_MULTICAST_DELEGATE(FRafGameUserSettingsApplied);

/**
 *  Raf's graphics settings: the engine's (window mode, resolution, VSync, frame rate limit, scalability and render
 *  scale) plus field of view, anti-aliasing method and brightness. There's one per PC, saved to GameUserSettings.ini.
 *  The engine creates it because Config/DefaultEngine.ini names it as GameUserSettingsClassName.
 *
 *  Applying a window mode or resolution in the editor would resize the editor's own window, so ApplyAndSave only
 *  saves those two there. They take effect in Standalone and packaged games.
 */
UCLASS(config=GameUserSettings, configdonotcheckdefaults)
class URafGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:

	/** Field of view a fresh install gets, in degrees */
	static constexpr float DefaultFieldOfView = 90.f;

	/** Called after the settings are applied, so cameras and the like can pick up new values */
	FRafGameUserSettingsApplied OnSettingsApplied;

	/** Constructor */
	URafGameUserSettings();

	/** Returns the engine's settings object, or null when GameUserSettingsClassName names another class */
	static URafGameUserSettings* Get();

	/** Returns the settings the screen edits, as stored in this object */
	FRafGraphicsSettings GetGraphicsSettings() const;

	/** Stores Settings in this object without applying them */
	void SetGraphicsSettings(const FRafGraphicsSettings& Settings);

	/** Returns the defaults: borderless at the desktop resolution, the engine's default quality, the project's anti-aliasing and screen percentage */
	FRafGraphicsSettings GetDefaultGraphicsSettings() const;

	/** Runs the hardware benchmark (a short hitch) and returns Current with the quality levels and render scale it recommends. Applies nothing. */
	FRafGraphicsSettings RunAutoDetect(const FRafGraphicsSettings& Current);

	/** Applies and saves the settings. In the editor, the window mode and resolution are saved but not applied. */
	void ApplyAndSave();

	/** Returns the field of view the player chose, in degrees */
	float GetFieldOfView() const { return FieldOfView; }

	/** Returns the anti-aliasing method to use: the player's, or the project's until they pick one */
	EAntiAliasingMethod GetAntiAliasingMethod() const;

	/** Returns the display gamma to use: the player's, or the engine's until they pick one */
	float GetDisplayGamma() const;

	/** Returns how many levels a scalability group has, from Config/BaseScalability.ini (5: low to cinematic) */
	static int32 GetQualityLevelCount(ERafQualityGroup Group);

	//~ Begin UGameUserSettings Interface
	virtual void SetToDefaults() override;
	virtual void ApplyNonResolutionSettings() override;
	//~ End UGameUserSettings Interface

protected:

	/** Field of view in degrees, for a camera at ARafPlayerCameraManager's reference FOV */
	UPROPERTY(config)
	float FieldOfView;

	/**
	 *  Anti-aliasing method (r.AntiAliasingMethod) as an EAntiAliasingMethod value, or -1 for the project's, from
	 *  Project Settings > Rendering. An int rather than the enum: an enum property can't save a "not set" value
	 *  (AAM_MAX saved as "(INVALID)", which failed to load and made the cook fail).
	 */
	UPROPERTY(config)
	int32 AntiAliasingOverride;

	/** Display gamma (UEngine::DisplayGamma); higher is brighter. 0 means the engine's. */
	UPROPERTY(config)
	float DisplayGamma;

private:

	/** Sets field of view, anti-aliasing and gamma to their defaults */
	void SetExtrasToDefaults();

	/** Returns the anti-aliasing method set in Project Settings > Rendering */
	static EAntiAliasingMethod GetProjectAntiAliasingMethod();

	/** Returns the display gamma from the engine config */
	static float GetEngineDisplayGamma();
};
