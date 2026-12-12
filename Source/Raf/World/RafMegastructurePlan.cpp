#include "RafMegastructurePlan.h"
#include "RafCaveSites.h"
#include "RafTerrainCaves.h"
#include "RafTerrainNoise.h"
#include "Raf.h"
#include "Misc/Crc.h"
#include <atomic>

namespace RafMegastructuresPrivate
{
	/**
	 *  Steepest slope of Perlin3D, per noise unit: the largest a search over every gradient choice found is 3.75, at a
	 *  lattice cell's center, and this leaves a little room
	 */
	constexpr double PerlinSlopeBound = 3.8;

	/** Room left between a pocket and the nearest cave wall or ceiling, beyond what the bounds need: about one cell of the mesh */
	constexpr double ClearanceMargin = 400.0;

	/** Rounds of unbending a cell's point; each brings the place closer while the bend stretches less than twice */
	constexpr int32 UnbendRounds = 16;

	/** Farthest the bend may still put an unbent place from its cell's point; a cell whose point unbends worse is skipped */
	constexpr double MaxUnbendResidual = 100.0;

	/** Returns Value divided by Divisor, rounded down, also below zero */
	int64 FloorDivide(int64 Value, int64 Divisor)
	{
		const int64 Quotient = Value / Divisor;
		return Value % Divisor < 0 ? Quotient - 1 : Quotient;
	}

	/** Returns the lattice cell along one axis that Coordinate falls in, kept within a range no world reaches */
	int64 ToCell(double Coordinate, double Size)
	{
		constexpr double Limit = 1.0e15;
		return static_cast<int64>(FMath::Clamp(FMath::FloorToDouble(Coordinate / Size), -Limit, Limit));
	}

	/** Returns whether region A's key comes before B's: X, then Y, then Z */
	bool IsKeyLess(const FIntVector& A, const FIntVector& B)
	{
		if (A.X != B.X)
		{
			return A.X < B.X;
		}
		if (A.Y != B.Y)
		{
			return A.Y < B.Y;
		}
		return A.Z < B.Z;
	}
}

FTransform FRafMegastructurePlan::FRoom::GetTransform() const
{
	return FTransform(FRotator(0.0, 90.0 * QuarterTurns, 0.0), GetFloor());
}

FRafMegastructurePlan::FRafMegastructurePlan(const FRafTerrainSettings& InSettings, const FRafCaveSites& InSites, const FRafTerrainCaves& InCaves, TFunction<double(double, double)> InGroundHeight, uint64 InSeed)
	: Sites(InSites)
	, Caves(InCaves)
	, GroundHeight(MoveTemp(InGroundHeight))
	, Regions(MaxBytes)
{
	using namespace RafMegastructuresPrivate;
	using namespace RafTerrainNoise;

	bEnabled = InSettings.bCaves && InSettings.bMegastructures;
	Chance = InSettings.MegastructureChance;
	PocketHalfSize = InSettings.MegastructurePocketSize * 0.5;
	CellSize = InSettings.CaveCellSize;
	CellHeight = InSettings.CaveCellHeight;

	// whole cells, the nearest to the spacing, so every cell belongs to exactly one region
	const int32 AcrossCells = FMath::Max(1, FMath::RoundToInt32(InSettings.MegastructureSpacing / CellSize));
	const int32 UpCells = FMath::Max(1, FMath::RoundToInt32(InSettings.MegastructureSpacing / CellHeight));
	RegionCells = FIntVector(AcrossCells, AcrossCells, UpCells);
	MinRoomDistance = 0.5 * FMath::Min(AcrossCells * CellSize, UpCells * CellHeight);

	// A tunnel's walls reach at most this far from its edge, its ridges included, and the rounded mouths where tunnels
	// open into halls a quarter of the rounding beyond. A hall's walls stand out from its faces by less than the ridges.
	const double WallReach = InSettings.CaveMaxRadius * (1.0 + InSettings.CaveWallRoughness * (2.0 * FRafTerrainCaves::NoiseBound - 1.0))
		+ 0.25 * InSettings.CaveHollowMouthRounding * InSettings.CaveMaxRadius;

	// The bend moves points by Cave Meander of a cell, along noise one Cave Turn Distance across (less up and down, for
	// flat cells), so it stretches distances by at most this
	const double Flatness = CellHeight / CellSize;
	const double Stretch = 1.0 + InSettings.CaveMeander * CellSize / InSettings.CaveTurnDistance * PerlinSlopeBound * FMath::Sqrt(2.0 + Flatness * Flatness);

	// A pocket's farthest corner lands within Stretch times its half diagonal of the cell's point in the bent space the
	// caves are looked up in; tunnels and halls keep WallReach of their cells' faces
	RoomClearance = Stretch * PocketHalfSize.Size() + WallReach + ClearanceMargin;

	// A hall's ceiling follows its roof of rock, and the ridges bring it down by at most Cave Wall Roughness of Cave Max
	// Radius
	Roof = FMath::Max(InSettings.CaveHollowCellRoof, InSettings.CaveMinDepth) + static_cast<double>(InSettings.CaveWallRoughness) * InSettings.CaveMaxRadius + ClearanceMargin;

	// A cell's point is at most half the cell's smaller side from its nearest face, so cells that small can take no
	// room at all. Then the plan is off, so nothing builds regions for nothing.
	const double MostClearance = 0.5 * FMath::Min(CellSize, CellHeight);
	if (bEnabled && RoomClearance > MostClearance)
	{
		bEnabled = false;
		static std::atomic<bool> bReported{ false };
		if (!bReported.exchange(true))
		{
			UE_LOG(LogRaf, Warning, TEXT("Megastructures are on, but no cave cell can take a room: a room needs its cell's point %.0f m from the cell's nearest face, and cave cells %.0f x %.0f m leave at most %.0f m. Make the cave cells bigger, or Megastructure Pocket Size smaller. Later terrain fields don't report this again."),
				RoomClearance / 100.0, CellSize / 100.0, CellHeight / 100.0, MostClearance / 100.0);
		}
	}

	ChanceSeed = Mix(InSeed);
	CellSeed = Mix(InSeed + 1);
	TurnSeed = Mix(InSeed + 2);
	PrioritySeed = Mix(InSeed + 3);
}

TSharedRef<const FRafMegastructurePlan::FRegion> FRafMegastructurePlan::GetRegion(const FIntVector& Key) const
{
	return Regions.Get(Key, [this, &Key]() { return BuildRegion(Key); });
}

bool FRafMegastructurePlan::IsRoomCell(const FInt64Vector& Cell) const
{
	using namespace RafMegastructuresPrivate;

	if (!bEnabled)
	{
		return false;
	}

	// a region past what a region key holds is never gathered for pockets either, so it holds no room anywhere
	const int64 X = FloorDivide(Cell.X, RegionCells.X);
	const int64 Y = FloorDivide(Cell.Y, RegionCells.Y);
	const int64 Z = FloorDivide(Cell.Z, RegionCells.Z);
	if (X < MIN_int32 || Y < MIN_int32 || Z < MIN_int32 || X > MAX_int32 || Y > MAX_int32 || Z > MAX_int32)
	{
		return false;
	}
	const TSharedRef<const FRegion> Region = GetRegion(FIntVector(static_cast<int32>(X), static_cast<int32>(Y), static_cast<int32>(Z)));
	return Region->HasRoom() && Region->Room.Cell == Cell;
}

bool FRafMegastructurePlan::GetRoomsNear(const FVector& Position, double Radius, TArray<TSharedRef<const FRegion>>& OutRegions, bool bWithGivenWay) const
{
	OutRegions.Reset();
	if (!bEnabled)
	{
		return true;
	}

	FIntVector First;
	FIntVector Last;
	if (!GetRegionRange(FBox(Position - FVector(Radius), Position + FVector(Radius)), First, Last))
	{
		return false;
	}
	for (int32 Z = First.Z; Z <= Last.Z; ++Z)
	{
		for (int32 Y = First.Y; Y <= Last.Y; ++Y)
		{
			for (int32 X = First.X; X <= Last.X; ++X)
			{
				TSharedRef<const FRegion> Region = GetRegion(FIntVector(X, Y, Z));
				if (Region->bPlaced && (bWithGivenWay || !Region->bGaveWay) && FVector::DistSquared(Region->Room.GetFloor(), Position) <= Radius * Radius)
				{
					OutRegions.Add(MoveTemp(Region));
				}
			}
		}
	}
	return true;
}

bool FRafMegastructurePlan::GatherPockets(const FBox& Box, TArray<FPocket>& OutPockets) const
{
	if (!bEnabled)
	{
		return true;
	}

	FIntVector First;
	FIntVector Last;
	if (!GetRegionRange(Box, First, Last))
	{
		return false;
	}
	for (int32 Z = First.Z; Z <= Last.Z; ++Z)
	{
		for (int32 Y = First.Y; Y <= Last.Y; ++Y)
		{
			for (int32 X = First.X; X <= Last.X; ++X)
			{
				const TSharedRef<const FRegion> Region = GetRegion(FIntVector(X, Y, Z));
				if (!Region->HasRoom())
				{
					continue;
				}
				const FRoom& Room = Region->Room;
				if (FBox(Room.Center - Room.PocketHalfSize, Room.Center + Room.PocketHalfSize).Intersect(Box))
				{
					FPocket& Pocket = OutPockets.AddDefaulted_GetRef();
					Pocket.Center = Room.Center;
					Pocket.HalfSize = Room.PocketHalfSize;
				}
			}
		}
	}
	return true;
}

double FRafMegastructurePlan::GetPocketDistance(const FVector& Position, const FPocket& Pocket)
{
	// a box's signed distance: only sqrt, which rounds the same everywhere, so every machine gets the same bits
	const FVector Beyond = (Position - Pocket.Center).GetAbs() - Pocket.HalfSize;
	const double Outside = FVector(FMath::Max(Beyond.X, 0.0), FMath::Max(Beyond.Y, 0.0), FMath::Max(Beyond.Z, 0.0)).Size();
	const double Inside = FMath::Min(FMath::Max3(Beyond.X, Beyond.Y, Beyond.Z), 0.0);
	return Outside + Inside;
}

int32 FRafMegastructurePlan::Verify(TArray<FString>& OutMismatches) const
{
	const TArray<TPair<FIntVector, TSharedRef<const FRegion>>> Kept = Regions.GetAll();
	for (const TPair<FIntVector, TSharedRef<const FRegion>>& Pair : Kept)
	{
		if (!IsSame(*BuildRegion(Pair.Key), *Pair.Value))
		{
			OutMismatches.Add(FString::Printf(TEXT("region (%d, %d, %d)"), Pair.Key.X, Pair.Key.Y, Pair.Key.Z));
		}
	}
	return Kept.Num();
}

FString FRafMegastructurePlan::GetDetails() const
{
	const TArray<TPair<FIntVector, TSharedRef<const FRegion>>> Kept = Regions.GetAll();
	int32 RoomCount = 0;
	int32 GaveWayCount = 0;
	for (const TPair<FIntVector, TSharedRef<const FRegion>>& Pair : Kept)
	{
		RoomCount += Pair.Value->HasRoom() ? 1 : 0;
		GaveWayCount += Pair.Value->bPlaced && Pair.Value->bGaveWay ? 1 : 0;
	}
	return FString::Printf(TEXT("Regions are %d x %d x %d cave cells (%.0f x %.0f x %.0f m). Of the %d kept, %d hold a room, %d more placed one that gave way to a closer neighbour, and the rest found no cell with room for one. A cell takes a room only with its point %.0f m from its nearest face, and the pocket's top %.0f m under the ground."),
		RegionCells.X, RegionCells.Y, RegionCells.Z, RegionCells.X * CellSize / 100.0, RegionCells.Y * CellSize / 100.0, RegionCells.Z * CellHeight / 100.0,
		Kept.Num(), RoomCount, GaveWayCount, RoomClearance / 100.0, Roof / 100.0);
}

TSharedRef<const FRafMegastructurePlan::FRegion> FRafMegastructurePlan::BuildRegion(const FIntVector& Key) const
{
	using namespace RafMegastructuresPrivate;

	const TSharedRef<FRegion> Region = MakeShared<FRegion>();
	Region->Key = Key;

	// Place
	Region->bPlaced = PlaceRoom(Key, Region->Room);

	// Spacing, from the neighbours' Place alone; the higher priority keeps its room, and the lower key on a tie
	if (Region->bPlaced)
	{
		const double MinSquared = MinRoomDistance * MinRoomDistance;
		for (int32 DZ = -1; DZ <= 1 && !Region->bGaveWay; ++DZ)
		{
			for (int32 DY = -1; DY <= 1 && !Region->bGaveWay; ++DY)
			{
				for (int32 DX = -1; DX <= 1 && !Region->bGaveWay; ++DX)
				{
					if (DX == 0 && DY == 0 && DZ == 0)
					{
						continue;
					}
					const FIntVector Neighbour = Key + FIntVector(DX, DY, DZ);
					FRoom Other;
					if (PlaceRoom(Neighbour, Other) && FVector::DistSquared(Other.Center, Region->Room.Center) < MinSquared
						&& (Other.Priority > Region->Room.Priority || (Other.Priority == Region->Room.Priority && IsKeyLess(Neighbour, Key))))
					{
						Region->bGaveWay = true;
					}
				}
			}
		}
	}

	Region->Hash = HashRegion(*Region);
	return Region;
}

bool FRafMegastructurePlan::PlaceRoom(const FIntVector& Key, FRoom& OutRoom) const
{
	using namespace RafMegastructuresPrivate;
	using namespace RafTerrainNoise;

	if (!bEnabled || ToUnit(HashPoint(ChanceSeed, Key.X, Key.Y, Key.Z)) >= Chance)
	{
		return false;
	}

	// The turn is the region's, so every cell it tries gets the same pocket. Quarter turns keep the pocket aligned with
	// the world's axes, so its distance needs no sine or cosine; it's as deterministic as the rest of the terrain.
	const int32 QuarterTurns = static_cast<int32>(HashPoint(TurnSeed, Key.X, Key.Y, Key.Z) >> 62);
	const FVector HalfSize = (QuarterTurns & 1) ? FVector(PocketHalfSize.Y, PocketHalfSize.X, PocketHalfSize.Z) : PocketHalfSize;
	const FInt64Vector First(static_cast<int64>(Key.X) * RegionCells.X, static_cast<int64>(Key.Y) * RegionCells.Y, static_cast<int64>(Key.Z) * RegionCells.Z);

	for (int32 Attempt = 0; Attempt < MaxAttempts; ++Attempt)
	{
		// each attempt its own hash, 21 bits per axis
		const uint64 Hash = HashPoint(CellSeed + static_cast<uint64>(Attempt), Key.X, Key.Y, Key.Z);
		const FInt64Vector Cell(
			First.X + static_cast<int64>((Hash & 0x1FFFFF) % static_cast<uint64>(RegionCells.X)),
			First.Y + static_cast<int64>(((Hash >> 21) & 0x1FFFFF) % static_cast<uint64>(RegionCells.Y)),
			First.Z + static_cast<int64>(((Hash >> 42) & 0x1FFFFF) % static_cast<uint64>(RegionCells.Z)));

		// a solid cell that keeps its point
		const FRafCaveSites::FSite Site = Sites.BuildRawSite(Cell);
		if (!Site.bHasPoint || Site.bHollow)
		{
			continue;
		}

		// Room to the cell's nearest face: half the way to the nearest kept neighbouring point. Only the 26 direct
		// neighbours can come closer than the cell's smaller side, so farther points can't bring it below half that.
		double Clearance = 0.5 * FMath::Min(CellSize, CellHeight);
		for (int64 DZ = -1; DZ <= 1; ++DZ)
		{
			for (int64 DY = -1; DY <= 1; ++DY)
			{
				for (int64 DX = -1; DX <= 1; ++DX)
				{
					if (DX == 0 && DY == 0 && DZ == 0)
					{
						continue;
					}
					const FRafCaveSites::FSite Neighbour = Sites.BuildRawSite(FInt64Vector(Cell.X + DX, Cell.Y + DY, Cell.Z + DZ));
					if (Neighbour.bHasPoint)
					{
						Clearance = FMath::Min(Clearance, 0.5 * FVector::Dist(Neighbour.Point, Site.Point));
					}
				}
			}
		}
		if (Clearance < RoomClearance)
		{
			continue;
		}

		// The place in the world that the bend moves onto the point. Each round lands within the bend of the point,
		// whether or not it has settled, and a place the bend doesn't bring back close enough is skipped.
		FVector Center = Site.Point;
		for (int32 Round = 0; Round < UnbendRounds; ++Round)
		{
			Center = Site.Point - (Caves.GetBentPosition(Center) - Center);
		}
		const double Residual = FVector::Dist(Caves.GetBentPosition(Center), Site.Point);
		if (Residual > MaxUnbendResidual || Clearance < RoomClearance + Residual)
		{
			continue;
		}

		// below the ceiling the cell's hall will have, which also keeps the pocket where the caves are at full strength
		const double Top = Center.Z + HalfSize.Z;
		bool bDeepEnough = GroundHeight(Center.X, Center.Y) - Top >= Roof;
		for (int32 Corner = 0; Corner < 4 && bDeepEnough; ++Corner)
		{
			const double X = Center.X + ((Corner & 1) ? HalfSize.X : -HalfSize.X);
			const double Y = Center.Y + ((Corner & 2) ? HalfSize.Y : -HalfSize.Y);
			bDeepEnough = GroundHeight(X, Y) - Top >= Roof;
		}
		if (!bDeepEnough)
		{
			continue;
		}

		OutRoom.Cell = Cell;
		OutRoom.Point = Site.Point;
		OutRoom.Center = Center;
		OutRoom.PocketHalfSize = HalfSize;
		OutRoom.QuarterTurns = QuarterTurns;
		OutRoom.Priority = HashPoint(PrioritySeed, Key.X, Key.Y, Key.Z);
		return true;
	}
	return false;
}

bool FRafMegastructurePlan::GetRegionRange(const FBox& Box, FIntVector& OutFirst, FIntVector& OutLast) const
{
	using namespace RafMegastructuresPrivate;

	// A room's cell point lies inside its cell, the pocket's center within the bend of that point, and the pocket within
	// its half size, whichever way it's turned, of the center
	const double Across = FMath::Max(PocketHalfSize.X, PocketHalfSize.Y);
	const FVector Reach = Caves.GetBendBound() + FVector(Across, Across, PocketHalfSize.Z);
	const FVector Min = Box.Min - Reach;
	const FVector Max = Box.Max + Reach;

	const int64 FirstX = FloorDivide(ToCell(Min.X, CellSize), RegionCells.X);
	const int64 FirstY = FloorDivide(ToCell(Min.Y, CellSize), RegionCells.Y);
	const int64 FirstZ = FloorDivide(ToCell(Min.Z, CellHeight), RegionCells.Z);
	const int64 LastX = FloorDivide(ToCell(Max.X, CellSize), RegionCells.X);
	const int64 LastY = FloorDivide(ToCell(Max.Y, CellSize), RegionCells.Y);
	const int64 LastZ = FloorDivide(ToCell(Max.Z, CellHeight), RegionCells.Z);
	// each span is checked before they're multiplied, so the product can't overflow
	const int64 SpanX = LastX - FirstX + 1;
	const int64 SpanY = LastY - FirstY + 1;
	const int64 SpanZ = LastZ - FirstZ + 1;
	if (SpanX > MaxRegionsAtOnce || SpanY > MaxRegionsAtOnce || SpanZ > MaxRegionsAtOnce || SpanX * SpanY * SpanZ > MaxRegionsAtOnce
		|| FirstX < MIN_int32 || FirstY < MIN_int32 || FirstZ < MIN_int32 || LastX > MAX_int32 || LastY > MAX_int32 || LastZ > MAX_int32)
	{
		return false;
	}
	OutFirst = FIntVector(static_cast<int32>(FirstX), static_cast<int32>(FirstY), static_cast<int32>(FirstZ));
	OutLast = FIntVector(static_cast<int32>(LastX), static_cast<int32>(LastY), static_cast<int32>(LastZ));
	return true;
}

uint32 FRafMegastructurePlan::HashRegion(const FRegion& Region)
{
	uint32 Hash = FCrc::MemCrc32(&Region.Key, sizeof(Region.Key));
	const uint8 Flags[2] = { static_cast<uint8>(Region.bPlaced), static_cast<uint8>(Region.bGaveWay) };
	Hash = FCrc::MemCrc32(Flags, sizeof(Flags), Hash);
	if (Region.bPlaced)
	{
		const FRoom& Room = Region.Room;
		Hash = FCrc::MemCrc32(&Room.Cell, sizeof(Room.Cell), Hash);
		Hash = FCrc::MemCrc32(&Room.Point, sizeof(Room.Point), Hash);
		Hash = FCrc::MemCrc32(&Room.Center, sizeof(Room.Center), Hash);
		Hash = FCrc::MemCrc32(&Room.PocketHalfSize, sizeof(Room.PocketHalfSize), Hash);
		Hash = FCrc::MemCrc32(&Room.QuarterTurns, sizeof(Room.QuarterTurns), Hash);
		Hash = FCrc::MemCrc32(&Room.Priority, sizeof(Room.Priority), Hash);
	}
	return Hash;
}

bool FRafMegastructurePlan::IsSame(const FRegion& A, const FRegion& B)
{
	if (A.Hash != B.Hash || A.Key != B.Key || A.bPlaced != B.bPlaced || A.bGaveWay != B.bGaveWay)
	{
		return false;
	}
	return !A.bPlaced || (A.Room.Cell == B.Room.Cell && A.Room.Point == B.Room.Point && A.Room.Center == B.Room.Center
		&& A.Room.PocketHalfSize == B.Room.PocketHalfSize && A.Room.QuarterTurns == B.Room.QuarterTurns && A.Room.Priority == B.Room.Priority);
}
