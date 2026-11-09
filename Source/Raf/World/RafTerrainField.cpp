#include "RafTerrainField.h"
#include "RafTerrainNoise.h"

namespace RafTerrainNoise
{
	/** Band around the surface that a skipped cave segment must stay out of; see FRafTerrainField::GetCaveReach */
	constexpr double SurfaceBand = 1000.0;

	/** Number of ridge layers in the mountains */
	constexpr int32 MountainLayers = 4;

	/** Half-width of the blend between plains and mountains, in mountain-region noise units */
	constexpr double MountainBlend = 0.2;
}

FRafTerrainField::FRafTerrainField(const FRafTerrainSettings& InSettings, int32 InSeed)
	: Settings(InSettings)
	, Seed(InSeed)
{
	// ClampMin and ClampMax only apply in the details panel, so guard against values set from code or config
	Settings.HillSize = FMath::Max(Settings.HillSize, 1.0f);
	Settings.HillLayers = FMath::Clamp(Settings.HillLayers, 1, 10);
	Settings.HillRoughness = FMath::Clamp(Settings.HillRoughness, 0.0f, 1.0f);
	Settings.MountainSize = FMath::Max(Settings.MountainSize, 1.0f);
	Settings.MountainRegionSize = FMath::Max(Settings.MountainRegionSize, 1.0f);
	Settings.MountainCoverage = FMath::Clamp(Settings.MountainCoverage, 0.0f, 1.0f);
	Settings.CaveRegionSize = FMath::Max(Settings.CaveRegionSize, 100.0f);
	Settings.CavesPerRegion = FMath::Clamp(Settings.CavesPerRegion, 0.0f, 8.0f);
	Settings.CaveMinLength = FMath::Max(Settings.CaveMinLength, 100.0f);
	Settings.CaveMaxLength = FMath::Max(Settings.CaveMaxLength, Settings.CaveMinLength);
	Settings.CaveMinRadius = FMath::Max(Settings.CaveMinRadius, 10.0f);
	Settings.CaveMaxRadius = FMath::Max(Settings.CaveMaxRadius, Settings.CaveMinRadius);
	Settings.CaveRadiusVariation = FMath::Clamp(Settings.CaveRadiusVariation, 0.0f, 0.9f);
	Settings.CaveMinDepth = FMath::Max(Settings.CaveMinDepth, 0.0f);
	Settings.CaveMaxDepth = FMath::Max(Settings.CaveMaxDepth, Settings.CaveMinDepth);
	Settings.CaveTurnDistance = FMath::Max(Settings.CaveTurnDistance, 100.0f);
	Settings.CaveMaxSlope = FMath::Clamp(Settings.CaveMaxSlope, 0.0f, 80.0f);
	Settings.CaveEdgeRounding = FMath::Max(Settings.CaveEdgeRounding, 0.0f);
	Settings.CaveSegmentLength = FMath::Max(Settings.CaveSegmentLength, 10.0f);

	using namespace RafTerrainNoise;
	const uint64 BaseSeed = Mix(static_cast<uint64>(static_cast<uint32>(InSeed)));
	HillSeed = Mix(BaseSeed + 1);
	MountainSeed = Mix(BaseSeed + 2);
	MountainMaskSeed = Mix(BaseSeed + 3);
	CaveSeed = Mix(BaseSeed + 4);

	CaveReach = Settings.CaveEdgeRounding + SurfaceBand;
}

double FRafTerrainField::GetGroundHeight(double X, double Y) const
{
	using namespace RafTerrainNoise;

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

void FRafTerrainField::GatherCaveSegments(const FBox& Box, TArray<FRafCaveSegment>& OutSegments) const
{
	if (Settings.CavesPerRegion <= 0.0f || !Box.IsValid)
	{
		return;
	}

	// a worm can end up its full length away from where it starts, and its segments reach beyond its walls
	const double Reach = Settings.CaveMaxLength + Settings.CaveMaxRadius * (1.0 + Settings.CaveRadiusVariation) + CaveReach;
	const double RegionSize = Settings.CaveRegionSize;
	const int64 MinRegionX = FMath::FloorToInt64((Box.Min.X - Reach) / RegionSize);
	const int64 MaxRegionX = FMath::FloorToInt64((Box.Max.X + Reach) / RegionSize);
	const int64 MinRegionY = FMath::FloorToInt64((Box.Min.Y - Reach) / RegionSize);
	const int64 MaxRegionY = FMath::FloorToInt64((Box.Max.Y + Reach) / RegionSize);

	TArray<FRafCaveSegment> RegionSegments;
	for (int64 RegionY = MinRegionY; RegionY <= MaxRegionY; ++RegionY)
	{
		for (int64 RegionX = MinRegionX; RegionX <= MaxRegionX; ++RegionX)
		{
			RegionSegments.Reset();
			GenerateRegionWorms(RegionX, RegionY, RegionSegments);

			for (const FRafCaveSegment& Segment : RegionSegments)
			{
				if (Segment.Bounds.Intersect(Box))
				{
					OutSegments.Add(Segment);
				}
			}
		}
	}
}

void FRafTerrainField::GenerateRegionWorms(int64 RegionX, int64 RegionY, TArray<FRafCaveSegment>& OutSegments) const
{
	using namespace RafTerrainNoise;

	FRandom Random(HashPoint(CaveSeed, RegionX, RegionY));

	int32 WormCount = FMath::FloorToInt32(Settings.CavesPerRegion);
	if (Random.NextUnit() < Settings.CavesPerRegion - WormCount)
	{
		++WormCount;
	}

	const double SegmentLength = Settings.CaveSegmentLength;
	const double MaxSlope = FMath::DegreesToRadians(static_cast<double>(Settings.CaveMaxSlope));

	for (int32 Worm = 0; Worm < WormCount; ++Worm)
	{
		// draw everything about the worm up front, so the random sequence doesn't depend on the worm's length
		const double StartX = (static_cast<double>(RegionX) + Random.NextUnit()) * Settings.CaveRegionSize;
		const double StartY = (static_cast<double>(RegionY) + Random.NextUnit()) * Settings.CaveRegionSize;
		const double Depth = Random.Range(Settings.CaveMinDepth, Settings.CaveMaxDepth);
		const double Length = Random.Range(Settings.CaveMinLength, Settings.CaveMaxLength);
		const double Radius = Random.Range(Settings.CaveMinRadius, Settings.CaveMaxRadius);
		const double StartYaw = Random.Range(0.0, 2.0 * UE_DOUBLE_PI);
		const uint64 TurnSeed = Random.NextBits();
		const uint64 SlopeSeed = Random.NextBits();
		const uint64 WidthSeed = Random.NextBits();

		// the tunnel narrows to a point over this distance at both ends instead of stopping in a round cap
		const double TaperLength = FMath::Min(Radius * 2.0, Length * 0.5);
		const auto RadiusAt = [&](double Distance)
		{
			const double Swell = 1.0 + Settings.CaveRadiusVariation * Perlin1D(WidthSeed, Distance / Settings.CaveTurnDistance);
			const double Taper = FMath::SmoothStep(0.0, TaperLength, Distance) * FMath::SmoothStep(0.0, TaperLength, Length - Distance);
			return Radius * Swell * Taper;
		};

		FVector Position(StartX, StartY, GetGroundHeight(StartX, StartY) - Depth);
		const int32 SegmentCount = FMath::Max(1, FMath::CeilToInt32(Length / SegmentLength));

		for (int32 Index = 0; Index < SegmentCount; ++Index)
		{
			const double Distance = Index * SegmentLength;
			const double EndDistance = FMath::Min(Distance + SegmentLength, Length);
			const double Turn = Distance / Settings.CaveTurnDistance;
			const double Yaw = StartYaw + UE_DOUBLE_PI * Perlin1D(TurnSeed, Turn);
			const double Pitch = MaxSlope * Perlin1D(SlopeSeed, Turn);
			const FVector Direction(FMath::Cos(Pitch) * FMath::Cos(Yaw), FMath::Cos(Pitch) * FMath::Sin(Yaw), FMath::Sin(Pitch));

			FRafCaveSegment& Segment = OutSegments.AddDefaulted_GetRef();
			Segment.Start = Position;
			Segment.End = Position + Direction * (EndDistance - Distance);
			Segment.StartRadius = RadiusAt(Distance);
			Segment.EndRadius = RadiusAt(EndDistance);

			const double Grow = FMath::Max(Segment.StartRadius, Segment.EndRadius) + CaveReach;
			Segment.Bounds = FBox(Segment.Start.ComponentMin(Segment.End), Segment.Start.ComponentMax(Segment.End)).ExpandBy(Grow);

			Position = Segment.End;
		}
	}
}

double FRafTerrainField::GetDensity(const FVector& Position, double GroundHeight, TConstArrayView<FRafCaveSegment> Segments) const
{
	const double Ground = GroundHeight - Position.Z;

	// distance from the nearest tunnel wall, negative inside a tunnel
	double Tunnel = TNumericLimits<double>::Max();
	for (const FRafCaveSegment& Segment : Segments)
	{
		// skipping by the segment's own bounds, never by which segments a caller gathered, keeps the result the same in
		// every chunk that samples this position
		if (!Segment.Bounds.IsInsideOrOn(Position))
		{
			continue;
		}

		const FVector Axis = Segment.End - Segment.Start;
		const double AxisLengthSquared = Axis.SizeSquared();
		const double T = AxisLengthSquared > UE_DOUBLE_SMALL_NUMBER
			? FMath::Clamp(FVector::DotProduct(Position - Segment.Start, Axis) / AxisLengthSquared, 0.0, 1.0)
			: 0.0;
		const double Radius = FMath::Lerp(Segment.StartRadius, Segment.EndRadius, T);
		Tunnel = FMath::Min(Tunnel, FVector::Dist(Position, Segment.Start + Axis * T) - Radius);
	}

	if (Tunnel == TNumericLimits<double>::Max())
	{
		return Ground;
	}

	// rock is where the point is both below the ground and outside every tunnel
	return RafTerrainNoise::SmoothMin(Ground, Tunnel, Settings.CaveEdgeRounding);
}
