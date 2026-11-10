#include "RafTerrainField.h"
#include "RafTerrainNoise.h"

namespace RafTerrainFieldPrivate
{
	/** Number of ridge layers in the mountains */
	constexpr int32 MountainLayers = 4;

	/** Half-width of the blend between plains and mountains, in mountain-region noise units */
	constexpr double MountainBlend = 0.2;
}

FRafTerrainField::FRafTerrainField(const FRafTerrainSettings& InSettings, int32 InSeed)
	: Settings(CorrectSettings(InSettings))
	, Seed(InSeed)
	, Caves(Settings, GetBaseSeed(InSeed))
{
	using namespace RafTerrainNoise;
	const uint64 BaseSeed = GetBaseSeed(InSeed);
	HillSeed = Mix(BaseSeed + 1);
	MountainSeed = Mix(BaseSeed + 2);
	MountainMaskSeed = Mix(BaseSeed + 3);
}

FRafTerrainSettings FRafTerrainField::CorrectSettings(const FRafTerrainSettings& InSettings)
{
	FRafTerrainSettings Corrected = InSettings;

	// ClampMin and ClampMax only apply in the details panel, so guard against values set from code or config
	Corrected.HillSize = FMath::Max(Corrected.HillSize, 1.0f);
	Corrected.HillLayers = FMath::Clamp(Corrected.HillLayers, 1, 10);
	Corrected.HillRoughness = FMath::Clamp(Corrected.HillRoughness, 0.0f, 1.0f);
	Corrected.MountainSize = FMath::Max(Corrected.MountainSize, 1.0f);
	Corrected.MountainRegionSize = FMath::Max(Corrected.MountainRegionSize, 1.0f);
	Corrected.MountainCoverage = FMath::Clamp(Corrected.MountainCoverage, 0.0f, 1.0f);
	Corrected.CaveCellSize = FMath::Max(Corrected.CaveCellSize, 100.0f);
	Corrected.CaveCellHeight = FMath::Max(Corrected.CaveCellHeight, 100.0f);
	Corrected.CaveMinPointSpacing = FMath::Clamp(Corrected.CaveMinPointSpacing, 0.0f, 1.0f);
	Corrected.CaveHollowCellChance = FMath::Clamp(Corrected.CaveHollowCellChance, 0.0f, 1.0f);
	Corrected.CaveHollowCellRoof = FMath::Max(Corrected.CaveHollowCellRoof, 0.0f);
	Corrected.CaveHollowMouthRounding = FMath::Clamp(Corrected.CaveHollowMouthRounding, 0.0f, 2.0f);
	Corrected.CaveMinDepth = FMath::Max(Corrected.CaveMinDepth, 0.0f);
	Corrected.CaveEndLength = FMath::Max(Corrected.CaveEndLength, 0.0f);
	Corrected.CaveMinRadius = FMath::Max(Corrected.CaveMinRadius, 10.0f);
	Corrected.CaveMaxRadius = FMath::Max(Corrected.CaveMaxRadius, Corrected.CaveMinRadius);
	Corrected.CaveMeander = FMath::Clamp(Corrected.CaveMeander, 0.0f, 0.5f);
	Corrected.CaveTurnDistance = FMath::Max(Corrected.CaveTurnDistance, 100.0f);
	Corrected.CaveWallRoughness = FMath::Clamp(Corrected.CaveWallRoughness, 0.0f, 1.0f);
	Corrected.CaveWallRidgeSize = FMath::Max(Corrected.CaveWallRidgeSize, 100.0f);
	Corrected.CaveEdgeRounding = FMath::Max(Corrected.CaveEdgeRounding, 0.0f);
	return Corrected;
}

uint64 FRafTerrainField::GetBaseSeed(int32 InSeed)
{
	return RafTerrainNoise::Mix(static_cast<uint64>(static_cast<uint32>(InSeed)));
}

double FRafTerrainField::GetGroundHeight(double X, double Y) const
{
	using namespace RafTerrainNoise;
	using namespace RafTerrainFieldPrivate;

	double Height = Settings.BaseHeight + Settings.HillHeight * Fbm2D(HillSeed, X / Settings.HillSize, Y / Settings.HillSize, Settings.HillLayers, Settings.HillRoughness);

	if (Settings.MountainHeight > 0.0f && Settings.MountainCoverage > 0.0f)
	{
		// mountains rise where a broad noise layer passes a threshold set by the coverage
		const double Threshold = 1.0 - 2.0 * Settings.MountainCoverage;
		const double Region = Perlin2D(MountainMaskSeed, X / Settings.MountainRegionSize, Y / Settings.MountainRegionSize);
		const double Mask = FMath::SmoothStep(Threshold - MountainBlend, Threshold + MountainBlend, Region);
		if (Mask > 0.0)
		{
			Height += Settings.MountainHeight * Mask * Ridged2D(MountainSeed, X / Settings.MountainSize, Y / Settings.MountainSize, MountainLayers);
		}
	}

	return Height;
}

double FRafTerrainField::GetDensity(const FVector& Position, double GroundHeight, double CaveDistance) const
{
	const double Ground = GroundHeight - Position.Z;

	// rock is where the point is both below the ground and outside every tunnel
	return RafTerrainNoise::SmoothMin(Ground, CaveDistance, Settings.CaveEdgeRounding);
}
