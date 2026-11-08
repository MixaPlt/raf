#include "RafTerrainField.h"

namespace RafTerrainNoise
{
	/** Band around the surface that a skipped cave segment must stay out of; see FRafTerrainField::GetCaveReach */
	constexpr double SurfaceBand = 1000.0;

	/** Number of ridge layers in the mountains */
	constexpr int32 MountainLayers = 4;

	/** Half-width of the blend between plains and mountains, in mountain-region noise units */
	constexpr double MountainBlend = 0.2;

	/** SplitMix64's finalizer: spreads every bit of Value over the whole result */
	uint64 Mix(uint64 Value)
	{
		Value ^= Value >> 30;
		Value *= 0xBF58476D1CE4E5B9ull;
		Value ^= Value >> 27;
		Value *= 0x94D049BB133111EBull;
		Value ^= Value >> 31;
		return Value;
	}

	/** Hash of the lattice point X, Y in the noise layer LayerSeed */
	uint64 HashPoint(uint64 LayerSeed, int64 X, int64 Y)
	{
		return Mix(LayerSeed ^ Mix(static_cast<uint64>(X) ^ Mix(static_cast<uint64>(Y) + 0x9E3779B97F4A7C15ull)));
	}

	/** Hash of the lattice point X in the noise layer LayerSeed */
	uint64 HashPoint(uint64 LayerSeed, int64 X)
	{
		return Mix(LayerSeed ^ Mix(static_cast<uint64>(X) + 0x632BE59BD9B4E019ull));
	}

	/** Maps 53 bits of a hash to [0, 1) */
	double ToUnit(uint64 Hash)
	{
		return static_cast<double>(Hash >> 11) * (1.0 / 9007199254740992.0);
	}

	/** Perlin's quintic fade curve: smooth in value, slope and curvature at lattice points */
	double Fade(double T)
	{
		return T * T * T * (T * (T * 6.0 - 15.0) + 10.0);
	}

	/** 16 evenly spaced unit directions for the 2D noise gradients */
	constexpr double GradientDirections[16][2] = {
		{ 1.0, 0.0 }, { 0.9238795325112867, 0.3826834323650898 }, { 0.7071067811865476, 0.7071067811865476 }, { 0.3826834323650898, 0.9238795325112867 },
		{ 0.0, 1.0 }, { -0.3826834323650898, 0.9238795325112867 }, { -0.7071067811865476, 0.7071067811865476 }, { -0.9238795325112867, 0.3826834323650898 },
		{ -1.0, 0.0 }, { -0.9238795325112867, -0.3826834323650898 }, { -0.7071067811865476, -0.7071067811865476 }, { -0.3826834323650898, -0.9238795325112867 },
		{ 0.0, -1.0 }, { 0.3826834323650898, -0.9238795325112867 }, { 0.7071067811865476, -0.7071067811865476 }, { 0.9238795325112867, -0.3826834323650898 }
	};

	/** Dot product of the gradient at lattice point X, Y with the offset Dx, Dy from it */
	double Gradient2D(uint64 LayerSeed, int64 X, int64 Y, double Dx, double Dy)
	{
		const double* const Direction = GradientDirections[HashPoint(LayerSeed, X, Y) & 15];
		return Direction[0] * Dx + Direction[1] * Dy;
	}

	/** 2D gradient (Perlin) noise, roughly in -1..1, with features about one unit apart */
	double Perlin2D(uint64 LayerSeed, double X, double Y)
	{
		const double FloorX = FMath::FloorToDouble(X);
		const double FloorY = FMath::FloorToDouble(Y);
		const int64 X0 = static_cast<int64>(FloorX);
		const int64 Y0 = static_cast<int64>(FloorY);
		const double Fx = X - FloorX;
		const double Fy = Y - FloorY;

		const double N00 = Gradient2D(LayerSeed, X0, Y0, Fx, Fy);
		const double N10 = Gradient2D(LayerSeed, X0 + 1, Y0, Fx - 1.0, Fy);
		const double N01 = Gradient2D(LayerSeed, X0, Y0 + 1, Fx, Fy - 1.0);
		const double N11 = Gradient2D(LayerSeed, X0 + 1, Y0 + 1, Fx - 1.0, Fy - 1.0);

		const double U = Fade(Fx);
		const double V = Fade(Fy);

		// with unit gradients 2D Perlin noise stays within about ±0.71, so scale it to about ±1
		return FMath::Lerp(FMath::Lerp(N00, N10, U), FMath::Lerp(N01, N11, U), V) * UE_DOUBLE_SQRT_2;
	}

	/** 1D gradient noise in -1..1, with features about one unit apart */
	double Perlin1D(uint64 LayerSeed, double X)
	{
		const double FloorX = FMath::FloorToDouble(X);
		const int64 X0 = static_cast<int64>(FloorX);
		const double Fx = X - FloorX;
		const double Slope0 = ToUnit(HashPoint(LayerSeed, X0)) * 2.0 - 1.0;
		const double Slope1 = ToUnit(HashPoint(LayerSeed, X0 + 1)) * 2.0 - 1.0;

		// 1D gradient noise stays within ±0.5, so scale it to ±1
		return FMath::Lerp(Slope0 * Fx, Slope1 * (Fx - 1.0), Fade(Fx)) * 2.0;
	}

	/** Layered 2D noise (fractional Brownian motion), roughly in -1..1. Each layer is twice as fine as the one before. */
	double Fbm2D(uint64 LayerSeed, double X, double Y, int32 Layers, double Roughness)
	{
		double Sum = 0.0;
		double Total = 0.0;
		double Amplitude = 1.0;
		double Frequency = 1.0;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			Sum += Amplitude * Perlin2D(Mix(LayerSeed + Layer), X * Frequency, Y * Frequency);
			Total += Amplitude;
			Amplitude *= Roughness;
			Frequency *= 2.0;
		}
		return Total > 0.0 ? Sum / Total : 0.0;
	}

	/** Layered ridge noise in 0..1, with sharp crests where the underlying noise crosses zero */
	double Ridged2D(uint64 LayerSeed, double X, double Y, int32 Layers)
	{
		double Sum = 0.0;
		double Total = 0.0;
		double Amplitude = 1.0;
		double Frequency = 1.0;
		for (int32 Layer = 0; Layer < Layers; ++Layer)
		{
			const double Ridge = FMath::Clamp(1.0 - FMath::Abs(Perlin2D(Mix(LayerSeed + Layer), X * Frequency, Y * Frequency)), 0.0, 1.0);
			Sum += Amplitude * Ridge * Ridge;
			Total += Amplitude;
			Amplitude *= 0.5;
			Frequency *= 2.0;
		}
		return Total > 0.0 ? Sum / Total : 0.0;
	}

	/** Like FMath::Min, but blends A and B where they're within Smoothing of each other (polynomial smooth minimum) */
	double SmoothMin(double A, double B, double Smoothing)
	{
		if (Smoothing <= 0.0)
		{
			return FMath::Min(A, B);
		}

		const double H = FMath::Max(Smoothing - FMath::Abs(A - B), 0.0) / Smoothing;
		return FMath::Min(A, B) - H * H * Smoothing * 0.25;
	}

	/** Small deterministic random number generator (SplitMix64), for placing worms */
	struct FRandom
	{
		uint64 State;

		explicit FRandom(uint64 InSeed) : State(InSeed) {}

		/** Returns 64 random bits */
		uint64 NextBits()
		{
			State += 0x9E3779B97F4A7C15ull;
			return Mix(State);
		}

		/** Returns a number in [0, 1) */
		double NextUnit()
		{
			return ToUnit(NextBits());
		}

		/** Returns a number in [Min, Max) */
		double Range(double Min, double Max)
		{
			return Min + (Max - Min) * NextUnit();
		}
	};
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
