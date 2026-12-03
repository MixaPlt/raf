#include "RafBiomeField.h"
#include "RafBiomeDefinition.h"
#include "RafBiomeLibrary.h"
#include "RafSurfaceDefinition.h"
#include "RafTerrainField.h"
#include "RafTerrainNoise.h"
#include "Raf.h"
#include "Algo/IsSorted.h"
#include "Misc/Crc.h"

namespace RafBiomeFieldHelpers
{
	/** Weights smaller than this are left out */
	constexpr double MinWeight = 1.0e-3;

	/** Noise layers in the Temperature and Richness maps */
	constexpr int32 MapLayers = 3;

	/** Noise layers in surface rule patches */
	constexpr int32 PatchLayers = 2;

	/** Patch noise mostly stays within this of 0, so coverage is spread over that range */
	constexpr double PatchRange = 0.5;

	/** Returns 0 below Edge and 1 above it, blending over Blend centered on Edge */
	double Step(double Value, double Edge, double Blend)
	{
		if (Blend <= 0.0)
		{
			return Value >= Edge ? 1.0 : 0.0;
		}
		return FMath::SmoothStep(Edge - Blend * 0.5, Edge + Blend * 0.5, Value);
	}

	/** Returns 1 from Min to Max and 0 outside, blending over Blend centered on each end */
	double RangeFactor(double Value, double Min, double Max, double Blend)
	{
		return Step(Value, Min, Blend) * (1.0 - Step(Value, Max, Blend));
	}

	/** Adds Weight to Index's entry, adding the entry when there isn't one */
	void AddWeight(FRafBiomeWeights& Weights, int32 Index, double Weight)
	{
		for (FRafBiomeWeight& Entry : Weights)
		{
			if (Entry.Index == Index)
			{
				Entry.Weight += static_cast<float>(Weight);
				return;
			}
		}
		Weights.Add({ Index, static_cast<float>(Weight) });
	}

	/** Sorts weights strongest first, and equal weights by index, so every machine gets the same order */
	void SortWeights(FRafBiomeWeights& Weights)
	{
		Weights.Sort([](const FRafBiomeWeight& A, const FRafBiomeWeight& B)
		{
			return A.Weight != B.Weight ? A.Weight > B.Weight : A.Index < B.Index;
		});
	}

	/** Returns debug color number Index: hues a golden angle apart, so neighbouring numbers look different */
	FLinearColor PaletteColor(int32 Index, double HueOffset)
	{
		const double Hue = FMath::Frac(HueOffset + Index * 0.6180339887498949) * 360.0;
		return FLinearColor(static_cast<float>(Hue), 0.75f, 0.9f).HSVToLinearRGB();
	}
}

FRafBiomeField::FRafBiomeField(const URafBiomeLibrary& Library, int32 InSeed, FRafBiomeAssets& OutAssets)
	: Seed(InSeed)
{
	using namespace RafTerrainNoise;

	const FString LibraryName = Library.GetName();

	// ClampMin and ClampMax only apply in the details panel, so guard against values set from code or config
	SeaLevel = Library.SeaLevel;
	BorderWobbleSize = FMath::Max(Library.BorderWobbleSize, 100.0f);
	MapSize = FMath::Max(Library.MapSize, 100.0f);
	MapContrast = FMath::Clamp(Library.MapContrast, 0.1f, 5.0f);
	// the maps change by about Map Contrast over Map Size, which turns the border width into a distance between map values
	MapBlend = FMath::Max(Library.BiomeBorderWidth, 0.0f) * MapContrast / MapSize;
	CaveDepth = FMath::Max(Library.CaveDepth, 0.0f);
	CaveBlend = FMath::Max(Library.CaveBlend, 0.0f);
	GroundShapeRadius = FMath::Max(Library.GroundShapeRadius, 1.0f);

	// the terrain's own layers use BaseSeed + 1 to 4, so these stay clear of them
	const uint64 BaseSeed = Mix(static_cast<uint64>(static_cast<uint32>(InSeed)));
	TemperatureSeed = Mix(BaseSeed + 101);
	RichnessSeed = Mix(BaseSeed + 102);
	const uint64 WobbleSeed = Mix(BaseSeed + 103);
	const uint64 PatchSeed = Mix(BaseSeed + 104);

	OutAssets = FRafBiomeAssets();
	TMap<const URafSurfaceDefinition*, int32> SurfaceIndices;
	TMap<const URafBiomeDefinition*, int32> BiomeIndices;

	const auto AddSurface = [&](URafSurfaceDefinition* Surface) -> int32
	{
		const int32 Index = Surfaces.Num();
		FSurface& Compiled = Surfaces.AddDefaulted_GetRef();
		Compiled.Name = Surface->GetDisplayName().ToString();
		Compiled.Color = Surface->Color;
		Compiled.Roughness = FMath::Clamp(Surface->Roughness, 0.0f, 1.0f);
		SurfaceIndices.Add(Surface, Index);
		OutAssets.Surfaces.Add(Surface);
		return Index;
	};

	for (URafSurfaceDefinition* Surface : Library.Surfaces)
	{
		if (!Surface)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: Surfaces has an empty entry, which is skipped."), *LibraryName);
		}
		else if (SurfaceIndices.Contains(Surface))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s is in Surfaces more than once; only its first entry counts."), *LibraryName, *Surface->GetName());
		}
		else
		{
			AddSurface(Surface);
		}
	}

	const auto FindOrAddSurface = [&](URafSurfaceDefinition* Surface, const URafBiomeDefinition& User) -> int32
	{
		if (const int32* const Found = SurfaceIndices.Find(Surface))
		{
			return *Found;
		}
		UE_LOG(LogRaf, Warning, TEXT("%s: %s uses %s, which isn't in Surfaces, so it was added after them."), *LibraryName, *User.GetName(), *Surface->GetName());
		return AddSurface(Surface);
	};

	const auto AddBiome = [&](URafBiomeDefinition* Biome) -> int32
	{
		if (const int32* const Found = BiomeIndices.Find(Biome))
		{
			return *Found;
		}

		const int32 Index = Biomes.Num();
		BiomeIndices.Add(Biome, Index);
		OutAssets.Biomes.Add(Biome);

		FBiome Compiled;
		Compiled.Name = Biome->GetDisplayName().ToString();
		Compiled.MapPoint = FVector2D(FMath::Clamp(Biome->Temperature, 0.0f, 1.0f), FMath::Clamp(Biome->Richness, 0.0f, 1.0f));
		if (Biome->BaseSurface)
		{
			Compiled.BaseSurface = FindOrAddSurface(Biome->BaseSurface, *Biome);
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s has no Base Surface, so its ground shows the missing color (magenta)."), *LibraryName, *Biome->GetName());
		}

		// The asset name, unlike the biome's place in the library, is the same on every machine and when zones are
		// reordered, so patches keep their places
		const uint64 BiomeHash = Mix(PatchSeed ^ static_cast<uint64>(FCrc::StrCrc32(*Biome->GetName())));
		for (int32 RuleIndex = 0; RuleIndex < Biome->SurfaceRules.Num(); ++RuleIndex)
		{
			const FRafSurfaceRule& Source = Biome->SurfaceRules[RuleIndex];
			if (!Source.Surface)
			{
				UE_LOG(LogRaf, Warning, TEXT("%s: surface rule %d of %s has no Surface, so it's skipped."), *LibraryName, RuleIndex, *Biome->GetName());
				continue;
			}

			FRule& Rule = Compiled.Rules.AddDefaulted_GetRef();
			Rule.Surface = FindOrAddSurface(Source.Surface, *Biome);
			Rule.Opacity = FMath::Clamp(Source.Opacity, 0.0f, 1.0f);
			Rule.bLimitSlope = Source.bLimitSlope;
			Rule.MinSlope = FMath::Min(Source.MinSlope, Source.MaxSlope);
			Rule.MaxSlope = FMath::Max(Source.MinSlope, Source.MaxSlope);
			Rule.SlopeBlend = FMath::Max(Source.SlopeBlend, 0.0f);
			Rule.bLimitDepth = Source.bLimitDepth;
			Rule.MinDepth = FMath::Min(Source.MinDepth, Source.MaxDepth);
			Rule.MaxDepth = FMath::Max(Source.MinDepth, Source.MaxDepth);
			Rule.DepthBlend = FMath::Max(Source.DepthBlend, 0.0f);
			Rule.bLimitGroundShape = Source.bLimitGroundShape;
			Rule.MinGroundShape = FMath::Min(Source.MinGroundShape, Source.MaxGroundShape);
			Rule.MaxGroundShape = FMath::Max(Source.MinGroundShape, Source.MaxGroundShape);
			Rule.GroundShapeBlend = FMath::Max(Source.GroundShapeBlend, 0.0f);
			Rule.bPatches = Source.bPatches;
			Rule.PatchSize = FMath::Max(Source.PatchSize, 1.0f);
			Rule.PatchThreshold = (1.0 - 2.0 * FMath::Clamp(Source.PatchCoverage, 0.0f, 1.0f)) * RafBiomeFieldHelpers::PatchRange;
			Rule.PatchSoftness = FMath::Max(FMath::Clamp(Source.PatchSoftness, 0.0f, 1.0f) * RafBiomeFieldHelpers::PatchRange, 1.0e-3);
			Rule.PatchSeed = Mix(BiomeHash + RuleIndex);
		}

		Biomes.Add(MoveTemp(Compiled));
		return Index;
	};

	// zones from the surface down
	TArray<const FRafDepthZone*> SortedZones;
	for (const FRafDepthZone& Zone : Library.Zones)
	{
		SortedZones.Add(&Zone);
	}
	const bool bWasSorted = Algo::IsSorted(SortedZones, [](const FRafDepthZone* A, const FRafDepthZone* B) { return A->TopDepth < B->TopDepth; });
	SortedZones.StableSort([](const FRafDepthZone& A, const FRafDepthZone& B) { return A.TopDepth < B.TopDepth; });
	if (!bWasSorted)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: Zones aren't in order of Top Depth, so they were sorted."), *LibraryName);
	}

	for (int32 ZoneIndex = 0; ZoneIndex < SortedZones.Num(); ++ZoneIndex)
	{
		const FRafDepthZone& Source = *SortedZones[ZoneIndex];
		FZone& Zone = Zones.AddDefaulted_GetRef();
		Zone.Name = Source.DisplayName.IsEmpty() ? FString::Printf(TEXT("Zone %d"), ZoneIndex) : Source.DisplayName.ToString();
		Zone.TopDepth = Source.TopDepth;
		Zone.Wobble = FMath::Max(Source.BorderWobble, 0.0f);
		Zone.Blend = FMath::Max(Source.BorderBlend, 0.0f);
		Zone.WobbleSeed = Mix(WobbleSeed + ZoneIndex);
		OutAssets.ZoneNames.Add(FText::FromString(Zone.Name));

		for (URafBiomeDefinition* Biome : Source.Biomes)
		{
			if (Biome)
			{
				Zone.Biomes.AddUnique(AddBiome(Biome));
			}
			else
			{
				UE_LOG(LogRaf, Warning, TEXT("%s: zone %s has an empty Biomes entry, which is skipped."), *LibraryName, *Zone.Name);
			}
		}
		for (URafBiomeDefinition* Biome : Source.CaveBiomes)
		{
			if (Biome)
			{
				Zone.CaveBiomes.AddUnique(AddBiome(Biome));
			}
			else
			{
				UE_LOG(LogRaf, Warning, TEXT("%s: zone %s has an empty Cave Biomes entry, which is skipped."), *LibraryName, *Zone.Name);
			}
		}

		if (Zone.Biomes.IsEmpty())
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: zone %s has no seafloor biomes, so its seafloor shows the missing color (magenta)."), *LibraryName, *Zone.Name);
		}
	}

	if (Zones.IsEmpty())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: Zones is empty, so the terrain shows the missing color (magenta) everywhere."), *LibraryName);
	}

	// Wobbling borders that can cross mix the zones above and below them oddly where they do
	for (int32 ZoneIndex = 2; ZoneIndex < Zones.Num(); ++ZoneIndex)
	{
		const FZone& Upper = Zones[ZoneIndex - 1];
		const FZone& Lower = Zones[ZoneIndex];
		if (Upper.TopDepth + Upper.Wobble + Upper.Blend * 0.5 > Lower.TopDepth - Lower.Wobble - Lower.Blend * 0.5)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: the top borders of zones %s and %s can cross. Move their Top Depths apart, or lower their Border Wobble or Border Blend."),
				*LibraryName, *Upper.Name, *Lower.Name);
		}
	}

	BuildTable();
}

int32 FRafBiomeField::GetGroundShapeCells(int32 CellSize) const
{
	return FMath::Max(1, FMath::RoundToInt32(GroundShapeRadius / FMath::Max(CellSize, 1)));
}

void FRafBiomeField::MakePoint(const FRafTerrainField& Terrain, int32 CellSize, const FVector& Position, const FVector3f& Normal, FRafBiomePoint& OutPoint) const
{
	const double Cell = FMath::Max(CellSize, 1);
	const int64 CellX = FMath::FloorToInt64(Position.X / Cell);
	const int64 CellY = FMath::FloorToInt64(Position.Y / Cell);

	// the four corners around the point, which RafTerrainPainter::PaintChunk blends the same way
	double Heights[4];
	double Shapes[4];
	GetGroundCorners(Terrain, CellSize, CellX, CellY, 2, 2, MakeArrayView(Heights), MakeArrayView(Shapes));

	const double Tx = Position.X / Cell - static_cast<double>(CellX);
	const double Ty = Position.Y / Cell - static_cast<double>(CellY);
	OutPoint.Position = Position;
	OutPoint.Normal = Normal;
	OutPoint.GroundHeight = Bilinear(Heights[0], Heights[1], Heights[2], Heights[3], Tx, Ty);
	OutPoint.GroundShape = Bilinear(Shapes[0], Shapes[1], Shapes[2], Shapes[3], Tx, Ty);
}

void FRafBiomeField::GetGroundCorners(const FRafTerrainField& Terrain, int32 CellSize, int64 FirstX, int64 FirstY, int32 CountX, int32 CountY, TArrayView<double> OutHeights, TArrayView<double> OutShapes) const
{
	check(OutHeights.Num() == CountX * CountY && OutShapes.Num() == CountX * CountY);
	const double Cell = FMath::Max(CellSize, 1);
	const int32 ShapeCells = GetGroundShapeCells(CellSize);

	// Heights on the grid, reaching ShapeCells past the block so the ground shape can be measured at its edges. Only the
	// cross through the block is read, so the grid's corners are skipped. Corner positions are whole multiples of the
	// cell size, exact in double, so a corner has the same height whichever block asks for it.
	const int32 Width = CountX + 2 * ShapeCells;
	const int32 Height = CountY + 2 * ShapeCells;
	TArray<double, TInlineAllocator<64>> Heights;
	Heights.SetNumUninitialized(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		const bool bInRows = Y >= ShapeCells && Y < ShapeCells + CountY;
		for (int32 X = 0; X < Width; ++X)
		{
			if (bInRows || (X >= ShapeCells && X < ShapeCells + CountX))
			{
				Heights[X + Y * Width] = Terrain.GetGroundHeight(static_cast<double>(FirstX + X - ShapeCells) * Cell, static_cast<double>(FirstY + Y - ShapeCells) * Cell);
			}
		}
	}

	for (int32 Y = 0; Y < CountY; ++Y)
	{
		for (int32 X = 0; X < CountX; ++X)
		{
			const int32 Center = (X + ShapeCells) + (Y + ShapeCells) * Width;
			OutHeights[X + Y * CountX] = Heights[Center];
			OutShapes[X + Y * CountX] = GetGroundShape(Heights[Center],
				Heights[Center - ShapeCells], Heights[Center + ShapeCells], Heights[Center - ShapeCells * Width], Heights[Center + ShapeCells * Width]);
		}
	}
}

FVector2D FRafBiomeField::GetMapValues(double X, double Y) const
{
	using namespace RafTerrainNoise;

	const double MapX = X / MapSize;
	const double MapY = Y / MapSize;
	// a few noise layers make the borders between biomes irregular, and the contrast spreads the values toward 0 and 1
	const double Temperature = 0.5 + MapContrast * Fbm2D(TemperatureSeed, MapX, MapY, RafBiomeFieldHelpers::MapLayers, 0.5);
	const double Richness = 0.5 + MapContrast * Fbm2D(RichnessSeed, MapX, MapY, RafBiomeFieldHelpers::MapLayers, 0.5);
	return FVector2D(FMath::Clamp(Temperature, 0.0, 1.0), FMath::Clamp(Richness, 0.0, 1.0));
}

double FRafBiomeField::GetCaveAmount(const FRafBiomePoint& Point) const
{
	const double BelowGround = Point.GroundHeight - Point.Position.Z;
	if (CaveBlend <= 0.0)
	{
		return BelowGround >= CaveDepth ? 1.0 : 0.0;
	}
	return FMath::SmoothStep(CaveDepth, CaveDepth + CaveBlend, BelowGround);
}

void FRafBiomeField::GetZoneWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const
{
	OutWeights.Reset();
	const int32 NumZones = Zones.Num();
	if (NumZones == 0)
	{
		return;
	}
	if (NumZones == 1)
	{
		OutWeights.Add({ 0, 1.0f });
		return;
	}

	const double Depth = GetDepth(Point.Position.Z);
	const double WobbleX = Point.Position.X / BorderWobbleSize;
	const double WobbleY = Point.Position.Y / BorderWobbleSize;

	// How far below each zone's top border the point is, from 0 above it to 1 below it. The first zone has no top
	// border, and nothing lies below the last one.
	TArray<double, TInlineAllocator<16>> Below;
	Below.SetNumUninitialized(NumZones + 1);
	Below[0] = 1.0;
	for (int32 ZoneIndex = 1; ZoneIndex < NumZones; ++ZoneIndex)
	{
		const FZone& Zone = Zones[ZoneIndex];
		const double Border = Zone.TopDepth + Zone.Wobble * RafTerrainNoise::Perlin2D(Zone.WobbleSeed, WobbleX, WobbleY);
		Below[ZoneIndex] = RafBiomeFieldHelpers::Step(Depth, Border, Zone.Blend);
	}
	Below[NumZones] = 0.0;

	// a zone is where the point is below its top border and above the next zone's
	double Total = 0.0;
	for (int32 ZoneIndex = 0; ZoneIndex < NumZones; ++ZoneIndex)
	{
		const double Weight = Below[ZoneIndex] * (1.0 - Below[ZoneIndex + 1]);
		if (Weight > 0.0)
		{
			OutWeights.Add({ ZoneIndex, static_cast<float>(Weight) });
			Total += Weight;
		}
	}

	// borders that cross, or that blend into each other, can make the weights add up to more than 1
	for (FRafBiomeWeight& Entry : OutWeights)
	{
		Entry.Weight = static_cast<float>(Entry.Weight / Total);
	}
	RafBiomeFieldHelpers::SortWeights(OutWeights);
}

void FRafBiomeField::AddMapBiomes(const TArray<int32>& Candidates, const FVector2D& MapValues, double Share, FRafBiomeWeights& OutWeights) const
{
	if (Share <= 0.0 || Candidates.IsEmpty())
	{
		return;
	}

	TArray<double, TInlineAllocator<16>> Distances;
	double Nearest = TNumericLimits<double>::Max();
	for (const int32 Biome : Candidates)
	{
		const double Distance = FVector2D::Distance(MapValues, Biomes[Biome].MapPoint);
		Distances.Add(Distance);
		Nearest = FMath::Min(Nearest, Distance);
	}

	// the nearest biome wins, and the ones whose distance is within the blend of it mix in, fading with the difference
	TArray<double, TInlineAllocator<16>> Weights;
	double Total = 0.0;
	for (const double Distance : Distances)
	{
		const double Weight = MapBlend > 0.0
			? 1.0 - FMath::SmoothStep(0.0, MapBlend, Distance - Nearest)
			: (Distance == Nearest ? 1.0 : 0.0);
		Weights.Add(Weight);
		Total += Weight;
	}

	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		if (Weights[Index] > 0.0)
		{
			RafBiomeFieldHelpers::AddWeight(OutWeights, Candidates[Index], Share * Weights[Index] / Total);
		}
	}
}

void FRafBiomeField::GetBiomeWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const
{
	OutWeights.Reset();

	FRafBiomeWeights ZoneWeights;
	GetZoneWeights(Point, ZoneWeights);
	if (ZoneWeights.IsEmpty())
	{
		return;
	}

	const FVector2D MapValues = GetMapValues(Point.Position.X, Point.Position.Y);
	const double Cave = GetCaveAmount(Point);
	for (const FRafBiomeWeight& ZoneWeight : ZoneWeights)
	{
		const FZone& Zone = Zones[ZoneWeight.Index];
		// a zone without cave biomes gives its caves the seafloor's
		const double CaveShare = Zone.CaveBiomes.IsEmpty() ? 0.0 : Cave;
		AddMapBiomes(Zone.Biomes, MapValues, ZoneWeight.Weight * (1.0 - CaveShare), OutWeights);
		AddMapBiomes(Zone.CaveBiomes, MapValues, ZoneWeight.Weight * CaveShare, OutWeights);
	}
	RafBiomeFieldHelpers::SortWeights(OutWeights);
}

double FRafBiomeField::GetRuleCover(const FRule& Rule, const FRafBiomePoint& Point, double Slope, double Depth) const
{
	double Cover = Rule.Opacity;
	if (Cover > 0.0 && Rule.bLimitSlope)
	{
		Cover *= RafBiomeFieldHelpers::RangeFactor(Slope, Rule.MinSlope, Rule.MaxSlope, Rule.SlopeBlend);
	}
	if (Cover > 0.0 && Rule.bLimitDepth)
	{
		Cover *= RafBiomeFieldHelpers::RangeFactor(Depth, Rule.MinDepth, Rule.MaxDepth, Rule.DepthBlend);
	}
	if (Cover > 0.0 && Rule.bLimitGroundShape)
	{
		Cover *= RafBiomeFieldHelpers::RangeFactor(Point.GroundShape, Rule.MinGroundShape, Rule.MaxGroundShape, Rule.GroundShapeBlend);
	}
	if (Cover > 0.0 && Rule.bPatches)
	{
		// 3D noise, so patches don't smear into streaks down cliffs and cave walls
		const FVector Scaled = Point.Position / Rule.PatchSize;
		const double Noise = RafTerrainNoise::Fbm3D(Rule.PatchSeed, Scaled.X, Scaled.Y, Scaled.Z, RafBiomeFieldHelpers::PatchLayers, 0.5);
		Cover *= FMath::SmoothStep(Rule.PatchThreshold - Rule.PatchSoftness, Rule.PatchThreshold + Rule.PatchSoftness, Noise);
	}
	return Cover;
}

void FRafBiomeField::GetSurfaceWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const
{
	OutWeights.Reset();

	FRafBiomeWeights BiomeWeights;
	GetBiomeWeights(Point, BiomeWeights);
	const int32 NumSurfaces = Surfaces.Num();
	if (BiomeWeights.IsEmpty() || NumSurfaces == 0)
	{
		return;
	}

	TArray<double, TInlineAllocator<64>> Totals;
	Totals.SetNumZeroed(NumSurfaces);
	TArray<double, TInlineAllocator<64>> Layers;
	Layers.SetNumUninitialized(NumSurfaces);

	const double Slope = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<double>(Point.Normal.Z), -1.0, 1.0)));
	const double Depth = GetDepth(Point.Position.Z);

	for (const FRafBiomeWeight& BiomeWeight : BiomeWeights)
	{
		const FBiome& Biome = Biomes[BiomeWeight.Index];
		if (Biome.BaseSurface == INDEX_NONE)
		{
			// its share stays uncovered and shows the missing color
			continue;
		}

		// each layer covers part of what the layers before it left, like paint
		FMemory::Memzero(Layers.GetData(), sizeof(double) * NumSurfaces);
		Layers[Biome.BaseSurface] = 1.0;
		for (const FRule& Rule : Biome.Rules)
		{
			const double Cover = GetRuleCover(Rule, Point, Slope, Depth);
			if (Cover <= 0.0)
			{
				continue;
			}
			for (double& Layer : Layers)
			{
				Layer *= 1.0 - Cover;
			}
			Layers[Rule.Surface] += Cover;
		}

		for (int32 Surface = 0; Surface < NumSurfaces; ++Surface)
		{
			Totals[Surface] += BiomeWeight.Weight * Layers[Surface];
		}
	}

	for (int32 Surface = 0; Surface < NumSurfaces; ++Surface)
	{
		if (Totals[Surface] >= RafBiomeFieldHelpers::MinWeight)
		{
			OutWeights.Add({ Surface, static_cast<float>(Totals[Surface]) });
		}
	}
	RafBiomeFieldHelpers::SortWeights(OutWeights);
}

void FRafBiomeField::GetPaintWeights(const FRafBiomePoint& Point, ERafBiomeView View, FRafBiomeWeights& OutWeights) const
{
	OutWeights.Reset();

	FRafBiomeWeights Weights;
	switch (View)
	{
	case ERafBiomeView::Surfaces:
	case ERafBiomeView::SurfaceIds:
		GetSurfaceWeights(Point, Weights);
		break;
	case ERafBiomeView::Biomes:
		GetBiomeWeights(Point, Weights);
		break;
	case ERafBiomeView::Zones:
		GetZoneWeights(Point, Weights);
		break;
	case ERafBiomeView::Caves:
	{
		const double Cave = GetCaveAmount(Point);
		Weights.Add({ 0, static_cast<float>(1.0 - Cave) });
		Weights.Add({ 1, static_cast<float>(Cave) });
		break;
	}
	default:
		break;
	}

	const int32 FirstColumn = GetFirstColumn(View);
	FRafBiomeWeights Columns;
	double Total = 0.0;
	for (const FRafBiomeWeight& Entry : Weights)
	{
		if (Entry.Weight >= RafBiomeFieldHelpers::MinWeight)
		{
			Columns.Add({ FirstColumn + Entry.Index, Entry.Weight });
			Total += Entry.Weight;
		}
	}

	// what nothing covers, such as a zone without biomes, shows the missing color, so gaps in the library stand out
	const double Missing = 1.0 - Total;
	if (Missing >= RafBiomeFieldHelpers::MinWeight)
	{
		Columns.Add({ MissingColumn, static_cast<float>(Missing) });
	}
	RafBiomeFieldHelpers::SortWeights(Columns);

	const int32 Kept = FMath::Min(Columns.Num(), MaxPaintWeights);
	double KeptTotal = 0.0;
	for (int32 Index = 0; Index < Kept; ++Index)
	{
		KeptTotal += Columns[Index].Weight;
	}
	if (Kept == 0 || KeptTotal <= 0.0)
	{
		OutWeights.Add({ MissingColumn, 1.0f });
		return;
	}
	for (int32 Index = 0; Index < Kept; ++Index)
	{
		OutWeights.Add({ Columns[Index].Index, static_cast<float>(Columns[Index].Weight / KeptTotal) });
	}
}

int32 FRafBiomeField::GetFirstColumn(ERafBiomeView View) const
{
	switch (View)
	{
	case ERafBiomeView::Surfaces:
		return SurfaceColumns;
	case ERafBiomeView::SurfaceIds:
		return SurfaceIdColumns;
	case ERafBiomeView::Biomes:
		return BiomeColumns;
	case ERafBiomeView::Zones:
		return ZoneColumns;
	case ERafBiomeView::Caves:
		return CaveColumns;
	default:
		return MissingColumn;
	}
}

int32 FRafBiomeField::GetColumn(ERafBiomeView View, int32 Index) const
{
	return GetFirstColumn(View) + Index;
}

FLinearColor FRafBiomeField::GetColumnColor(int32 Column) const
{
	if (!Table.IsValidIndex(Column) || Column >= TableWidth)
	{
		return FLinearColor(1.0f, 0.0f, 1.0f);
	}
	const FLinearColor& Pixel = Table[Column];
	return FLinearColor(Pixel.R, Pixel.G, Pixel.B, 1.0f);
}

void FRafBiomeField::BuildTable()
{
	using RafBiomeFieldHelpers::PaletteColor;

	const int32 NumSurfaces = Surfaces.Num();
	SurfaceColumns = MissingColumn + 1;
	SurfaceIdColumns = SurfaceColumns + NumSurfaces;
	BiomeColumns = SurfaceIdColumns + NumSurfaces;
	ZoneColumns = BiomeColumns + Biomes.Num();
	CaveColumns = ZoneColumns + Zones.Num();
	TableWidth = CaveColumns + 2;

	// row 0 is color and roughness; the other rows stay zero until surfaces have textures
	Table.SetNumZeroed(TableWidth * TableRows);
	const auto SetColumn = [this](int32 Column, const FLinearColor& Color, float Roughness)
	{
		Table[Column] = FLinearColor(Color.R, Color.G, Color.B, Roughness);
	};

	SetColumn(MissingColumn, FLinearColor(1.0f, 0.0f, 1.0f), 0.5f);
	for (int32 Index = 0; Index < NumSurfaces; ++Index)
	{
		SetColumn(SurfaceColumns + Index, Surfaces[Index].Color, Surfaces[Index].Roughness);
		SetColumn(SurfaceIdColumns + Index, PaletteColor(Index, 0.0), 0.7f);
	}
	for (int32 Index = 0; Index < Biomes.Num(); ++Index)
	{
		SetColumn(BiomeColumns + Index, PaletteColor(Index, 0.33), 0.7f);
	}
	for (int32 Index = 0; Index < Zones.Num(); ++Index)
	{
		SetColumn(ZoneColumns + Index, PaletteColor(Index, 0.66), 0.7f);
	}
	SetColumn(CaveColumns, FLinearColor(0.1f, 0.35f, 0.9f), 0.7f);
	SetColumn(CaveColumns + 1, FLinearColor(1.0f, 0.45f, 0.05f), 0.7f);
}
