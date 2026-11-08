#include "RafGameUserSettings.h"
#include "ComponentRecreateRenderStateContext.h"
#include "Engine/Engine.h"
#include "Engine/RendererSettings.h"
#include "HAL/IConsoleManager.h"

namespace RafGameUserSettingsPrivate
{
	/** Returns the scalability field for Group */
	int32& QualityLevelOf(Scalability::FQualityLevels& Levels, ERafQualityGroup Group)
	{
		switch (Group)
		{
		case ERafQualityGroup::ViewDistance:		return Levels.ViewDistanceQuality;
		case ERafQualityGroup::Shadows:				return Levels.ShadowQuality;
		case ERafQualityGroup::GlobalIllumination:	return Levels.GlobalIlluminationQuality;
		case ERafQualityGroup::Reflections:			return Levels.ReflectionQuality;
		case ERafQualityGroup::AntiAliasing:		return Levels.AntiAliasingQuality;
		case ERafQualityGroup::Textures:			return Levels.TextureQuality;
		case ERafQualityGroup::Effects:				return Levels.EffectsQuality;
		case ERafQualityGroup::PostProcessing:		return Levels.PostProcessQuality;
		case ERafQualityGroup::Foliage:				return Levels.FoliageQuality;
		case ERafQualityGroup::Shading:				return Levels.ShadingQuality;
		default:									return Levels.LandscapeQuality;
		}
	}

	/** Copies the scalability groups into Settings */
	void ReadQualityLevels(const Scalability::FQualityLevels& Levels, FRafGraphicsSettings& Settings)
	{
		Scalability::FQualityLevels Source = Levels;
		for (int32 Group = 0; Group < static_cast<int32>(ERafQualityGroup::Count); ++Group)
		{
			Settings.QualityLevels[Group] = QualityLevelOf(Source, static_cast<ERafQualityGroup>(Group));
		}
	}

	/** Copies Settings' groups into the scalability levels */
	void WriteQualityLevels(const FRafGraphicsSettings& Settings, Scalability::FQualityLevels& Levels)
	{
		for (int32 Group = 0; Group < static_cast<int32>(ERafQualityGroup::Count); ++Group)
		{
			QualityLevelOf(Levels, static_cast<ERafQualityGroup>(Group)) = Settings.QualityLevels[Group];
		}
	}
}

FRafGraphicsSettings::FRafGraphicsSettings()
{
	QualityLevels.Init(Scalability::DefaultQualityLevel, static_cast<int32>(ERafQualityGroup::Count));
}

bool FRafGraphicsSettings::operator==(const FRafGraphicsSettings& Other) const
{
	// sliders round-trip through percentages, so tiny float differences don't count as changes
	constexpr float Tolerance = 1.e-3f;

	return WindowMode == Other.WindowMode
		&& Resolution == Other.Resolution
		&& bVSync == Other.bVSync
		&& FMath::IsNearlyEqual(FrameRateLimit, Other.FrameRateLimit, Tolerance)
		&& QualityLevels == Other.QualityLevels
		&& FMath::IsNearlyEqual(RenderScale, Other.RenderScale, Tolerance)
		&& AntiAliasingMethod == Other.AntiAliasingMethod
		&& FMath::IsNearlyEqual(FieldOfView, Other.FieldOfView, Tolerance)
		&& FMath::IsNearlyEqual(DisplayGamma, Other.DisplayGamma, Tolerance);
}

int32 FRafGraphicsSettings::GetPresetLevel() const
{
	const int32 Level = QualityLevels[0];
	for (int32 Group = 1; Group < static_cast<int32>(ERafQualityGroup::Landscape); ++Group)
	{
		if (QualityLevels[Group] != Level)
		{
			return INDEX_NONE;
		}
	}

	return Level;
}

void FRafGraphicsSettings::SetPresetLevel(int32 Level)
{
	for (int32& GroupLevel : QualityLevels)
	{
		GroupLevel = Level;
	}
}

URafGameUserSettings::URafGameUserSettings()
{
	// the base constructor already ran the base SetToDefaults; virtual calls don't reach this class from there
	SetExtrasToDefaults();
}

URafGameUserSettings* URafGameUserSettings::Get()
{
	return GEngine ? Cast<URafGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

FRafGraphicsSettings URafGameUserSettings::GetGraphicsSettings() const
{
	FRafGraphicsSettings Settings;
	Settings.WindowMode = GetFullscreenMode();

	// borderless always covers the desktop, whatever resolution was stored before
	Settings.Resolution = Settings.WindowMode == EWindowMode::WindowedFullscreen ? GetDesktopResolution() : GetScreenResolution();

	Settings.bVSync = IsVSyncEnabled();
	Settings.FrameRateLimit = GetFrameRateLimit();
	RafGameUserSettingsPrivate::ReadQualityLevels(ScalabilityQuality, Settings);
	Settings.RenderScale = ScalabilityQuality.ResolutionQuality;
	Settings.AntiAliasingMethod = GetAntiAliasingMethod();
	Settings.FieldOfView = FieldOfView;
	Settings.DisplayGamma = GetDisplayGamma();
	return Settings;
}

void URafGameUserSettings::SetGraphicsSettings(const FRafGraphicsSettings& Settings)
{
	SetFullscreenMode(Settings.WindowMode);

	if (Settings.Resolution.X > 0 && Settings.Resolution.Y > 0)
	{
		SetScreenResolution(Settings.Resolution);
	}

	SetVSyncEnabled(Settings.bVSync);
	SetFrameRateLimit(Settings.FrameRateLimit);
	RafGameUserSettingsPrivate::WriteQualityLevels(Settings, ScalabilityQuality);

	// set directly: SetResolutionScaleValueEx also rewrites the desired screen size used for recommendations
	ScalabilityQuality.ResolutionQuality = FMath::Clamp(Settings.RenderScale, Scalability::MinResolutionScale, Scalability::MaxResolutionScale);

	AntiAliasingOverride = static_cast<int32>(Settings.AntiAliasingMethod.GetValue());
	FieldOfView = Settings.FieldOfView;
	DisplayGamma = Settings.DisplayGamma;
}

FRafGraphicsSettings URafGameUserSettings::GetDefaultGraphicsSettings() const
{
	FRafGraphicsSettings Settings;
	Settings.WindowMode = GetDefaultWindowMode();
	Settings.Resolution = GetDesktopResolution();
	Settings.bVSync = false;
	Settings.FrameRateLimit = 0.f;

	Scalability::FQualityLevels DefaultLevels;
	DefaultLevels.SetDefaults();
	RafGameUserSettingsPrivate::ReadQualityLevels(DefaultLevels, Settings);
	Settings.RenderScale = DefaultLevels.ResolutionQuality;

	Settings.AntiAliasingMethod = GetProjectAntiAliasingMethod();
	Settings.FieldOfView = DefaultFieldOfView;
	Settings.DisplayGamma = GetEngineDisplayGamma();
	return Settings;
}

FRafGraphicsSettings URafGameUserSettings::RunAutoDetect(const FRafGraphicsSettings& Current)
{
	// the benchmark writes into ScalabilityQuality, which has to keep describing what's applied
	const Scalability::FQualityLevels AppliedLevels = ScalabilityQuality;
	RunHardwareBenchmark();

	FRafGraphicsSettings Recommended = Current;
	RafGameUserSettingsPrivate::ReadQualityLevels(ScalabilityQuality, Recommended);
	Recommended.RenderScale = ScalabilityQuality.ResolutionQuality;

	ScalabilityQuality = AppliedLevels;
	return Recommended;
}

void URafGameUserSettings::ApplyAndSave()
{
#if WITH_EDITOR
	if (GIsEditor)
	{
		// PIE's viewport sits in the editor's window, so applying a window mode or resolution would resize the editor
		{
			FGlobalComponentRecreateRenderStateContext RecreateRenderState;
			ApplyNonResolutionSettings();
		}

		RequestUIUpdate();
		SaveSettings();
		return;
	}
#endif

	ApplySettings(false);
}

EAntiAliasingMethod URafGameUserSettings::GetAntiAliasingMethod() const
{
	// -1 means the project's; anything else out of range (a hand-edited or old file) falls back to it too
	const bool bValidOverride = AntiAliasingOverride >= 0 && AntiAliasingOverride < static_cast<int32>(AAM_MAX);
	return bValidOverride ? static_cast<EAntiAliasingMethod>(AntiAliasingOverride) : GetProjectAntiAliasingMethod();
}

float URafGameUserSettings::GetDisplayGamma() const
{
	return DisplayGamma > 0.f ? DisplayGamma : GetEngineDisplayGamma();
}

int32 URafGameUserSettings::GetQualityLevelCount(ERafQualityGroup Group)
{
	Scalability::FQualityLevels Counts = Scalability::GetQualityLevelCounts();
	return FMath::Max(1, RafGameUserSettingsPrivate::QualityLevelOf(Counts, Group));
}

void URafGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	SetExtrasToDefaults();
}

void URafGameUserSettings::ApplyNonResolutionSettings()
{
	Super::ApplyNonResolutionSettings();

	// only when it changes: a game-setting priority would block later edits to the project setting in the editor
	if (IConsoleVariable* const AntiAliasingCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		const int32 Method = static_cast<int32>(GetAntiAliasingMethod());
		if (AntiAliasingCVar->GetInt() != Method)
		{
			AntiAliasingCVar->Set(Method, ECVF_SetByGameSetting);
		}
	}

	if (GEngine)
	{
		GEngine->DisplayGamma = GetDisplayGamma();
	}

	OnSettingsApplied.Broadcast();
}

void URafGameUserSettings::SetExtrasToDefaults()
{
	// "the project's" and "the engine's" until the player picks: other defaults may not be loaded while this constructs
	FieldOfView = DefaultFieldOfView;
	AntiAliasingOverride = INDEX_NONE;
	DisplayGamma = 0.f;
}

EAntiAliasingMethod URafGameUserSettings::GetProjectAntiAliasingMethod()
{
	const EAntiAliasingMethod Method = GetDefault<URendererSettings>()->DefaultFeatureAntiAliasing.GetValue();
	return Method < AAM_MAX ? Method : AAM_None;
}

float URafGameUserSettings::GetEngineDisplayGamma()
{
	const float Gamma = GetDefault<UEngine>()->DisplayGamma;
	return Gamma > 0.f ? Gamma : 2.2f;
}
