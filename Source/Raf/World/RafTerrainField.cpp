#include "RafTerrainField.h"
#include "RafTerrainNoise.h"
#include "RafWorldRecipe.h"

namespace RafTerrainFieldPrivate
{
	/** Number of ridge layers in the mountains */
	constexpr int32 MountainLayers = 4;

	/** Half-width of the blend between plains and mountains, in mountain-region noise units */
	constexpr double MountainBlend = 0.2;
}

FRafTerrainField::FRafTerrainField(const FRafWorldRecipe& Recipe)
	: Settings(Recipe.GetTerrain())
	, Seed(Recipe.GetSeed())
	, Caves(Settings, GetBaseSeed(Recipe.GetSeed()), [this](double X, double Y) { return GetGroundHeight(X, Y); })
	, Biomes(Recipe.GetBiomes())
{
	using namespace RafTerrainNoise;
	const uint64 BaseSeed = GetBaseSeed(Recipe.GetSeed());
	HillSeed = Mix(BaseSeed + 1);
	MountainSeed = Mix(BaseSeed + 2);
	MountainMaskSeed = Mix(BaseSeed + 3);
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
