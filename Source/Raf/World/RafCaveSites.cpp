#include "RafCaveSites.h"
#include "RafMegastructurePlan.h"
#include "RafTerrainNoise.h"
#include "RafVoronoiCell.h"
#include "Misc/Crc.h"

namespace RafCaveSitesPrivate
{
	/** Maps 21 bits of a hash, starting at Shift, to [0, 1) */
	double ToUnit21(uint64 Hash, int32 Shift)
	{
		return static_cast<double>((Hash >> Shift) & 0x1FFFFF) * (1.0 / 2097152.0);
	}

	/** Returns Value divided by TileCells, rounded down, also below zero, without overflowing anywhere */
	int64 ToTile(int64 Value)
	{
		constexpr int64 Cells = FRafCaveSites::TileCells;
		const int64 Quotient = Value / Cells;
		return Value % Cells < 0 ? Quotient - 1 : Quotient;
	}
}

FRafCaveSites::FRafCaveSites(const FRafTerrainSettings& InSettings, uint64 BaseSeed)
	: CellSize(InSettings.CaveCellSize)
	, CellHeight(InSettings.CaveCellHeight)
	, HollowCellChance(InSettings.CaveHollowCellChance)
	, Tiles(MaxBytes)
{
	using namespace RafTerrainNoise;
	CaveSeed = Mix(BaseSeed + 4);
	CavePrioritySeed = Mix(BaseSeed + 7);
	CaveHollowSeed = Mix(BaseSeed + 9);

	// Points two cells apart are always more than a cell's smaller side apart, so only direct neighbours can be too
	// close. Worked out in float, as the settings are, so it matches what the caves always used.
	MinPointDistance = InSettings.CaveMinPointSpacing * FMath::Min(InSettings.CaveCellSize, InSettings.CaveCellHeight);
}

void FRafCaveSites::GetSites(const FInt64Vector& First, const FIntVector& Count, TArray<FSite>& OutSites) const
{
	using namespace RafCaveSitesPrivate;
	OutSites.SetNum(Count.X * Count.Y * Count.Z);
	if (OutSites.IsEmpty())
	{
		return;
	}

	// tile by tile, so each tile is looked up once, copying the part of it inside the box
	const FInt64Vector Last(First.X + Count.X - 1, First.Y + Count.Y - 1, First.Z + Count.Z - 1);
	for (int64 TileZ = ToTile(First.Z); TileZ <= ToTile(Last.Z); ++TileZ)
	{
		for (int64 TileY = ToTile(First.Y); TileY <= ToTile(Last.Y); ++TileY)
		{
			for (int64 TileX = ToTile(First.X); TileX <= ToTile(Last.X); ++TileX)
			{
				const TSharedRef<const FTile> Tile = GetTile(FInt64Vector(TileX, TileY, TileZ));
				const FInt64Vector TileFirst(TileX * TileCells, TileY * TileCells, TileZ * TileCells);
				for (int64 Z = FMath::Max(First.Z, TileFirst.Z); Z <= FMath::Min(Last.Z, TileFirst.Z + TileCells - 1); ++Z)
				{
					for (int64 Y = FMath::Max(First.Y, TileFirst.Y); Y <= FMath::Min(Last.Y, TileFirst.Y + TileCells - 1); ++Y)
					{
						for (int64 X = FMath::Max(First.X, TileFirst.X); X <= FMath::Min(Last.X, TileFirst.X + TileCells - 1); ++X)
						{
							const int64 OutIndex = (X - First.X) + Count.X * ((Y - First.Y) + Count.Y * (Z - First.Z));
							const int64 TileIndex = (X - TileFirst.X) + TileCells * ((Y - TileFirst.Y) + TileCells * (Z - TileFirst.Z));
							OutSites[static_cast<int32>(OutIndex)] = Tile->Sites[static_cast<int32>(TileIndex)];
						}
					}
				}
			}
		}
	}
}

void FRafCaveSites::GetCellRange(const FVector& Center, double Radius, FInt64Vector& OutFirst, FInt64Vector& OutLast) const
{
	OutFirst = FInt64Vector(FMath::FloorToInt64((Center.X - Radius) / CellSize), FMath::FloorToInt64((Center.Y - Radius) / CellSize), FMath::FloorToInt64((Center.Z - Radius) / CellHeight));
	OutLast = FInt64Vector(FMath::FloorToInt64((Center.X + Radius) / CellSize), FMath::FloorToInt64((Center.Y + Radius) / CellSize), FMath::FloorToInt64((Center.Z + Radius) / CellHeight));
}

bool FRafCaveSites::GetSitesWithin(const FVector& Center, double Radius, TArray<FCellSite>& OutSites) const
{
	OutSites.Reset();
	FInt64Vector First;
	FInt64Vector Last;
	GetCellRange(Center, Radius, First, Last);
	const FInt64Vector Count(Last.X - First.X + 1, Last.Y - First.Y + 1, Last.Z - First.Z + 1);
	if (Count.X <= 0 || Count.Y <= 0 || Count.Z <= 0 || Count.X > MaxRangeCells || Count.Y > MaxRangeCells || Count.Z > MaxRangeCells
		|| Count.X * Count.Y * Count.Z > MaxRangeCells)
	{
		return false;
	}

	TArray<FSite> Box;
	GetSites(First, FIntVector(static_cast<int32>(Count.X), static_cast<int32>(Count.Y), static_cast<int32>(Count.Z)), Box);
	const double RadiusSquared = Radius * Radius;
	int32 Index = 0;
	for (int64 Z = First.Z; Z <= Last.Z; ++Z)
	{
		for (int64 Y = First.Y; Y <= Last.Y; ++Y)
		{
			for (int64 X = First.X; X <= Last.X; ++X)
			{
				const FSite& Site = Box[Index++];
				if (FVector::DistSquared(Site.Point, Center) <= RadiusSquared)
				{
					OutSites.Add({ FInt64Vector(X, Y, Z), Site });
				}
			}
		}
	}
	return true;
}

bool FRafCaveSites::FindNearest(const FVector& Point, double MaxDistance, FCellSite& OutSite) const
{
	// a cell's own point is usually within a cell of it, so start there and widen only when needed
	double Radius = FMath::Min(FMath::Max(CellSize, CellHeight), MaxDistance);
	TArray<FCellSite> Near;
	for (;;)
	{
		if (!GetSitesWithin(Point, Radius, Near))
		{
			return false;
		}
		const FCellSite* Best = nullptr;
		double BestSquared = 0.0;
		for (const FCellSite& Candidate : Near)
		{
			if (!Candidate.Site.bHasPoint)
			{
				continue;
			}
			const double Squared = FVector::DistSquared(Candidate.Site.Point, Point);
			if (!Best || Squared < BestSquared || (Squared == BestSquared && FRafVoronoiCell::IsIdLess(Candidate.Cell, Best->Cell)))
			{
				Best = &Candidate;
				BestSquared = Squared;
			}
		}

		// every site within Radius was read, so the nearest of them is the nearest of all
		if (Best)
		{
			OutSite = *Best;
			return true;
		}
		if (Radius >= MaxDistance)
		{
			return false;
		}
		Radius = FMath::Min(2.0 * Radius, MaxDistance);
	}
}

FRafCaveSites::FSite FRafCaveSites::BuildSite(const FInt64Vector& Cell) const
{
	FSite Site = BuildRawSite(Cell);

	// Megastructure halls. The plan only puts rooms in solid cells that keep their point, so other cells needn't ask it.
	if (Megastructures && Site.bHasPoint && !Site.bHollow && Megastructures->IsRoomCell(Cell))
	{
		Site.bHollow = true;
	}
	return Site;
}

FRafCaveSites::FSite FRafCaveSites::BuildRawSite(const FInt64Vector& Cell) const
{
	FSite Site;

	// Lattice
	Site.Point = GetCandidatePoint(Cell.X, Cell.Y, Cell.Z);

	// Spacing, from the neighbours' raw candidates, so a site needs no other site
	Site.bHasPoint = KeepsCellPoint(Cell.X, Cell.Y, Cell.Z, Site.Point);

	// Hollow
	Site.bHollow = Site.bHasPoint && IsHollowCell(Cell.X, Cell.Y, Cell.Z);
	return Site;
}

FRafLayerStats FRafCaveSites::GetStats() const
{
	return Tiles.GetStats();
}

int32 FRafCaveSites::Verify(TArray<FString>& OutMismatches) const
{
	const TArray<TPair<FInt64Vector, TSharedRef<const FTile>>> Kept = Tiles.GetAll();
	for (const TPair<FInt64Vector, TSharedRef<const FTile>>& Pair : Kept)
	{
		const FTile& KeptTile = *Pair.Value;
		const TSharedRef<const FTile> Fresh = BuildTile(Pair.Key);
		bool bSame = Fresh->Hash == KeptTile.Hash && Fresh->Key == KeptTile.Key && Fresh->Sites.Num() == KeptTile.Sites.Num();
		for (int32 Index = 0; bSame && Index < Fresh->Sites.Num(); ++Index)
		{
			const FSite& A = Fresh->Sites[Index];
			const FSite& B = KeptTile.Sites[Index];
			bSame = A.Point == B.Point && A.bHasPoint == B.bHasPoint && A.bHollow == B.bHollow;
		}
		if (!bSame)
		{
			OutMismatches.Add(FString::Printf(TEXT("tile (%lld, %lld, %lld)"), Pair.Key.X, Pair.Key.Y, Pair.Key.Z));
		}
	}
	return Kept.Num();
}

TSharedRef<const FRafCaveSites::FTile> FRafCaveSites::GetTile(const FInt64Vector& Key) const
{
	return Tiles.Get(Key, [this, &Key]() { return BuildTile(Key); });
}

TSharedRef<const FRafCaveSites::FTile> FRafCaveSites::BuildTile(const FInt64Vector& Key) const
{
	const TSharedRef<FTile> Tile = MakeShared<FTile>();
	Tile->Key = Key;
	Tile->Sites.Reserve(TileCells * TileCells * TileCells);
	for (int32 Z = 0; Z < TileCells; ++Z)
	{
		for (int32 Y = 0; Y < TileCells; ++Y)
		{
			for (int32 X = 0; X < TileCells; ++X)
			{
				Tile->Sites.Add(BuildSite(FInt64Vector(Key.X * TileCells + X, Key.Y * TileCells + Y, Key.Z * TileCells + Z)));
			}
		}
	}
	Tile->Hash = HashTile(*Tile);
	return Tile;
}

FVector FRafCaveSites::GetCandidatePoint(int64 CellX, int64 CellY, int64 CellZ) const
{
	using namespace RafTerrainNoise;
	using namespace RafCaveSitesPrivate;

	// one hash gives all three offsets, 21 bits each
	const uint64 Hash = HashPoint(CaveSeed, CellX, CellY, CellZ);
	return FVector(
		(static_cast<double>(CellX) + 0.5 + CellJitter * (ToUnit21(Hash, 0) - 0.5)) * CellSize,
		(static_cast<double>(CellY) + 0.5 + CellJitter * (ToUnit21(Hash, 21) - 0.5)) * CellSize,
		(static_cast<double>(CellZ) + 0.5 + CellJitter * (ToUnit21(Hash, 42) - 0.5)) * CellHeight);
}

bool FRafCaveSites::KeepsCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FVector& Candidate) const
{
	using namespace RafTerrainNoise;

	if (MinPointDistance <= 0.0)
	{
		return true;
	}

	const double MinSquared = FMath::Square(MinPointDistance);
	const double Size = CellSize;
	const double Height = CellHeight;
	// a neighbour's point lies within this much of its cell's center along each axis
	const double ReachXY = 0.5 * CellJitter * Size;
	const double ReachZ = 0.5 * CellJitter * Height;

	uint64 Priority = 0;
	bool bHasPriority = false;
	for (int64 OffsetZ = -1; OffsetZ <= 1; ++OffsetZ)
	{
		for (int64 OffsetY = -1; OffsetY <= 1; ++OffsetY)
		{
			for (int64 OffsetX = -1; OffsetX <= 1; ++OffsetX)
			{
				if (OffsetX == 0 && OffsetY == 0 && OffsetZ == 0)
				{
					continue;
				}
				const int64 X = CellX + OffsetX;
				const int64 Y = CellY + OffsetY;
				const int64 Z = CellZ + OffsetZ;

				// most neighbours can't have a point close enough, which their cell's bounds show without hashing them
				const double GapX = FMath::Max(FMath::Abs((static_cast<double>(X) + 0.5) * Size - Candidate.X) - ReachXY, 0.0);
				const double GapY = FMath::Max(FMath::Abs((static_cast<double>(Y) + 0.5) * Size - Candidate.Y) - ReachXY, 0.0);
				const double GapZ = FMath::Max(FMath::Abs((static_cast<double>(Z) + 0.5) * Height - Candidate.Z) - ReachZ, 0.0);
				if (GapX * GapX + GapY * GapY + GapZ * GapZ >= MinSquared
					|| FVector::DistSquared(Candidate, GetCandidatePoint(X, Y, Z)) >= MinSquared)
				{
					continue;
				}

				// of two points too close together, the one with the lower priority gives way. Equal priorities are all
				// but impossible, but the cell further along Z, then Y, then X wins them, so every machine agrees.
				if (!bHasPriority)
				{
					Priority = HashPoint(CavePrioritySeed, CellX, CellY, CellZ);
					bHasPriority = true;
				}
				const uint64 OtherPriority = HashPoint(CavePrioritySeed, X, Y, Z);
				const bool bOtherWins = OtherPriority != Priority
					? OtherPriority > Priority
					: (OffsetZ != 0 ? OffsetZ > 0 : (OffsetY != 0 ? OffsetY > 0 : OffsetX > 0));
				if (bOtherWins)
				{
					return false;
				}
			}
		}
	}
	return true;
}

bool FRafCaveSites::IsHollowCell(int64 CellX, int64 CellY, int64 CellZ) const
{
	// ToUnit stays below 1, so a chance of 1 hollows every cell
	return HollowCellChance > 0.0
		&& RafTerrainNoise::ToUnit(RafTerrainNoise::HashPoint(CaveHollowSeed, CellX, CellY, CellZ)) < HollowCellChance;
}

uint32 FRafCaveSites::HashTile(const FTile& Tile)
{
	uint32 Hash = FCrc::MemCrc32(&Tile.Key, sizeof(Tile.Key));
	for (const FSite& Site : Tile.Sites)
	{
		const double Point[3] = { Site.Point.X, Site.Point.Y, Site.Point.Z };
		const uint8 Flags = (Site.bHasPoint ? 1 : 0) | (Site.bHollow ? 2 : 0);
		Hash = FCrc::MemCrc32(Point, sizeof(Point), Hash);
		Hash = FCrc::MemCrc32(&Flags, sizeof(Flags), Hash);
	}
	return Hash;
}
