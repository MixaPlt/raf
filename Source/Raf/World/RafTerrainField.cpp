#include "RafTerrainField.h"
#include "RafTerrainNoise.h"

namespace RafTerrainNoise
{
	/** Number of ridge layers in the mountains */
	constexpr int32 MountainLayers = 4;

	/** Half-width of the blend between plains and mountains, in mountain-region noise units */
	constexpr double MountainBlend = 0.2;

	/** How far a cell's point may sit from the cell's center, as a share of the cell. Below 1, so the 3×3 search around a point still finds its nearest points. */
	constexpr double CellJitter = 0.9;

	/** Cell points a cave lookup weighs: the nearest few, enough to find every edge near the point and where each one ends */
	constexpr int32 CaveNearestPoints = 5;

	/** Maps 21 bits of a hash, starting at Shift, to [0, 1) */
	double ToUnit21(uint64 Hash, int32 Shift)
	{
		return static_cast<double>((Hash >> Shift) & 0x1FFFFF) * (1.0 / 2097152.0);
	}

	/** Returns 0 below Low, 1 above High, and a smooth step between; a hard step when they're equal */
	double CaveStep(double Value, double Low, double High)
	{
		if (High <= Low)
		{
			return Value >= High ? 1.0 : 0.0;
		}
		return FMath::SmoothStep(Low, High, Value);
	}

	/**
	 *  Returns the distance from the origin to the nearest Voronoi edge that Points form, or Far without one. Points are
	 *  relative to the origin. Every three of them have a line of places equally near all three, and the part of it
	 *  where no other point is nearer is an edge. Measuring to those parts, and not to the whole line of the three
	 *  nearest points, keeps the distance continuous where the three nearest points change, so tunnels meet without seams.
	 */
	double GetNearestEdgeDistance(const FVector* Points, int32 Count, double Far)
	{
		double Nearest = Far;
		for (int32 First = 0; First < Count; ++First)
		{
			for (int32 Second = First + 1; Second < Count; ++Second)
			{
				for (int32 Third = Second + 1; Third < Count; ++Third)
				{
					const FVector& Base = Points[First];
					const FVector ToSecond = Points[Second] - Base;
					const FVector ToThird = Points[Third] - Base;
					const FVector Normal = FVector::CrossProduct(ToSecond, ToThird);
					const double NormalSquared = Normal.SizeSquared();
					// three points nearly in a row have no edge nearby
					if (NormalSquared <= 1.0e-6 * ToSecond.SizeSquared() * ToThird.SizeSquared())
					{
						continue;
					}

					// the places equally near all three form the line through their circumcenter, square to their plane
					const FVector Center = Base + FVector::CrossProduct(ToSecond.SizeSquared() * ToThird - ToThird.SizeSquared() * ToSecond, Normal) / (2.0 * NormalSquared);
					const FVector Direction = Normal / FMath::Sqrt(NormalSquared);
					const double BaseSquared = FVector::DistSquared(Base, Center);

					// The line is an edge only where no other point is nearer, and each other point bounds it on one side:
					// at T along the line, the other point is no nearer while Offset + Slope * T >= 0.
					double Low = TNumericLimits<double>::Lowest();
					double High = TNumericLimits<double>::Max();
					bool bEdge = true;
					for (int32 Other = 0; Other < Count && bEdge; ++Other)
					{
						if (Other == First || Other == Second || Other == Third)
						{
							continue;
						}
						const double Offset = FVector::DistSquared(Points[Other], Center) - BaseSquared;
						const double Slope = -2.0 * FVector::DotProduct(Direction, Points[Other] - Base);
						if (Slope > 0.0)
						{
							Low = FMath::Max(Low, -Offset / Slope);
						}
						else if (Slope < 0.0)
						{
							High = FMath::Min(High, -Offset / Slope);
						}
						else if (Offset < 0.0)
						{
							bEdge = false;
						}
						bEdge = bEdge && Low <= High;
					}
					if (!bEdge)
					{
						continue;
					}

					// the nearest place on that edge to the origin
					const double Along = FMath::Clamp(-FVector::DotProduct(Center, Direction), Low, High);
					Nearest = FMath::Min(Nearest, (Center + Direction * Along).Size());
				}
			}
		}
		return Nearest;
	}

	/**
	 *  Returns how far the origin is from the nearest face between a hollow cell and a solid one: negative inside a
	 *  hollow cell, positive in a solid one. Points are relative to the origin, nearest first, and bHollow says which of
	 *  their cells are hollow. Two cells meet on the plane halfway between their points, so this is exact near the
	 *  faces, where the surface is. Far means that no hollow cell is among Points, and -Far that only hollow ones are.
	 */
	double GetHollowDistance(const FVector* Points, const bool* bHollow, int32 Count, double Far)
	{
		if (Count == 0)
		{
			return Far;
		}

		const bool bInside = bHollow[0];
		const double OwnSquared = Points[0].SizeSquared();
		double Nearest = Far;
		for (int32 Other = 1; Other < Count; ++Other)
		{
			if (bHollow[Other] != bInside)
			{
				// the plane halfway between the two points, which lies on the far side from the nearest point
				const double Separation = FVector::Dist(Points[0], Points[Other]);
				if (Separation > 0.0)
				{
					Nearest = FMath::Min(Nearest, (Points[Other].SizeSquared() - OwnSquared) / (2.0 * Separation));
				}
			}
		}
		return bInside ? -Nearest : Nearest;
	}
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
	Settings.CaveCellSize = FMath::Max(Settings.CaveCellSize, 100.0f);
	Settings.CaveCellHeight = FMath::Max(Settings.CaveCellHeight, 100.0f);
	Settings.CaveMinPointSpacing = FMath::Clamp(Settings.CaveMinPointSpacing, 0.0f, 1.0f);
	Settings.CaveHollowCellChance = FMath::Clamp(Settings.CaveHollowCellChance, 0.0f, 1.0f);
	Settings.CaveHollowCellRoof = FMath::Max(Settings.CaveHollowCellRoof, 0.0f);
	Settings.CaveHollowMouthRounding = FMath::Clamp(Settings.CaveHollowMouthRounding, 0.0f, 2.0f);
	Settings.CaveMinDepth = FMath::Max(Settings.CaveMinDepth, 0.0f);
	Settings.CaveEndLength = FMath::Max(Settings.CaveEndLength, 0.0f);
	Settings.CaveMinRadius = FMath::Max(Settings.CaveMinRadius, 10.0f);
	Settings.CaveMaxRadius = FMath::Max(Settings.CaveMaxRadius, Settings.CaveMinRadius);
	Settings.CaveMeander = FMath::Clamp(Settings.CaveMeander, 0.0f, 0.5f);
	Settings.CaveTurnDistance = FMath::Max(Settings.CaveTurnDistance, 100.0f);
	Settings.CaveWallRoughness = FMath::Clamp(Settings.CaveWallRoughness, 0.0f, 1.0f);
	Settings.CaveWallRidgeSize = FMath::Max(Settings.CaveWallRidgeSize, 100.0f);
	Settings.CaveEdgeRounding = FMath::Max(Settings.CaveEdgeRounding, 0.0f);

	using namespace RafTerrainNoise;
	const uint64 BaseSeed = Mix(static_cast<uint64>(static_cast<uint32>(InSeed)));
	HillSeed = Mix(BaseSeed + 1);
	MountainSeed = Mix(BaseSeed + 2);
	MountainMaskSeed = Mix(BaseSeed + 3);
	CaveSeed = Mix(BaseSeed + 4);
	CaveBendSeed = Mix(BaseSeed + 5);
	CaveWidthSeed = Mix(BaseSeed + 6);
	CavePrioritySeed = Mix(BaseSeed + 7);
	CaveRidgeSeed = Mix(BaseSeed + 8);
	CaveHollowSeed = Mix(BaseSeed + 9);

	// Flat cells stack closer than they're wide, so a point's nearest cell points can be more than one layer away
	CaveVerticalReach = FMath::Clamp(FMath::CeilToInt32(Settings.CaveCellSize / Settings.CaveCellHeight), 1, 4);

	// Points two cells apart are always more than a cell's smaller side apart, so only direct neighbours can be too close
	CaveMinPointDistance = Settings.CaveMinPointSpacing * FMath::Min(Settings.CaveCellSize, Settings.CaveCellHeight);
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

FVector FRafTerrainField::GetCandidatePoint(int64 CellX, int64 CellY, int64 CellZ) const
{
	using namespace RafTerrainNoise;

	// one hash gives all three offsets, 21 bits each
	const uint64 Hash = HashPoint(CaveSeed, CellX, CellY, CellZ);
	return FVector(
		(static_cast<double>(CellX) + 0.5 + CellJitter * (ToUnit21(Hash, 0) - 0.5)) * Settings.CaveCellSize,
		(static_cast<double>(CellY) + 0.5 + CellJitter * (ToUnit21(Hash, 21) - 0.5)) * Settings.CaveCellSize,
		(static_cast<double>(CellZ) + 0.5 + CellJitter * (ToUnit21(Hash, 42) - 0.5)) * Settings.CaveCellHeight);
}

bool FRafTerrainField::KeepsCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FVector& Candidate) const
{
	using namespace RafTerrainNoise;

	if (CaveMinPointDistance <= 0.0)
	{
		return true;
	}

	const double MinSquared = FMath::Square(CaveMinPointDistance);
	const double Size = Settings.CaveCellSize;
	const double Height = Settings.CaveCellHeight;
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

bool FRafTerrainField::IsHollowCell(int64 CellX, int64 CellY, int64 CellZ) const
{
	// ToUnit stays below 1, so a chance of 1 hollows every cell
	return Settings.CaveHollowCellChance > 0.0f
		&& RafTerrainNoise::ToUnit(RafTerrainNoise::HashPoint(CaveHollowSeed, CellX, CellY, CellZ)) < Settings.CaveHollowCellChance;
}

bool FRafTerrainField::GetCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FCaveCells* Cells, FVector& OutPoint, bool& bOutHollow) const
{
	if (Cells)
	{
		const int64 LocalX = CellX - Cells->FirstX;
		const int64 LocalY = CellY - Cells->FirstY;
		const int64 LocalZ = CellZ - Cells->FirstZ;
		if (LocalX >= 0 && LocalX < Cells->CountX && LocalY >= 0 && LocalY < Cells->CountY && LocalZ >= 0 && LocalZ < Cells->CountZ)
		{
			const FCaveCells::FCell& Cell = Cells->Cells[LocalX + Cells->CountX * (LocalY + Cells->CountY * LocalZ)];
			OutPoint = Cell.Point;
			bOutHollow = Cell.bHollow;
			return Cell.bHasPoint;
		}
	}

	OutPoint = GetCandidatePoint(CellX, CellY, CellZ);
	if (!KeepsCellPoint(CellX, CellY, CellZ, OutPoint))
	{
		bOutHollow = false;
		return false;
	}
	bOutHollow = IsHollowCell(CellX, CellY, CellZ);
	return true;
}

void FRafTerrainField::GatherCaveCells(const FVector& Min, const FVector& Max, FCaveCells& OutCells) const
{
	OutCells = FCaveCells();
	if (!Settings.bCaves)
	{
		return;
	}

	// Lookups are bent by up to Cave Meander of a cell, with room to spare since the noise can pass 1 a little, and
	// then search the cells around the bent point
	const double Size = Settings.CaveCellSize;
	const double Height = Settings.CaveCellHeight;
	const double BendXY = 1.5 * Settings.CaveMeander * Size;
	const double BendZ = 1.5 * Settings.CaveMeander * Height;
	OutCells.FirstX = FMath::FloorToInt64((Min.X - BendXY) / Size) - 1;
	OutCells.FirstY = FMath::FloorToInt64((Min.Y - BendXY) / Size) - 1;
	OutCells.FirstZ = FMath::FloorToInt64((Min.Z - BendZ) / Height) - CaveVerticalReach;
	const int64 CountX = FMath::FloorToInt64((Max.X + BendXY) / Size) + 1 - OutCells.FirstX + 1;
	const int64 CountY = FMath::FloorToInt64((Max.Y + BendXY) / Size) + 1 - OutCells.FirstY + 1;
	const int64 CountZ = FMath::FloorToInt64((Max.Z + BendZ) / Height) + CaveVerticalReach - OutCells.FirstZ + 1;

	// a box this big isn't one chunk's; its lookups find their cells as they go
	constexpr int64 MaxCells = 65536;
	if (CountX <= 0 || CountY <= 0 || CountZ <= 0 || CountX * CountY * CountZ > MaxCells)
	{
		OutCells = FCaveCells();
		return;
	}

	OutCells.CountX = static_cast<int32>(CountX);
	OutCells.CountY = static_cast<int32>(CountY);
	OutCells.CountZ = static_cast<int32>(CountZ);
	OutCells.Cells.SetNum(OutCells.CountX * OutCells.CountY * OutCells.CountZ);
	int32 Index = 0;
	for (int32 Z = 0; Z < OutCells.CountZ; ++Z)
	{
		for (int32 Y = 0; Y < OutCells.CountY; ++Y)
		{
			for (int32 X = 0; X < OutCells.CountX; ++X)
			{
				FCaveCells::FCell& Cell = OutCells.Cells[Index++];
				Cell.Point = GetCandidatePoint(OutCells.FirstX + X, OutCells.FirstY + Y, OutCells.FirstZ + Z);
				Cell.bHasPoint = KeepsCellPoint(OutCells.FirstX + X, OutCells.FirstY + Y, OutCells.FirstZ + Z, Cell.Point);
				Cell.bHollow = Cell.bHasPoint && IsHollowCell(OutCells.FirstX + X, OutCells.FirstY + Y, OutCells.FirstZ + Z);
			}
		}
	}
}

double FRafTerrainField::GetCaveDistance(const FVector& Position, double GroundHeight, const FCaveCells* Cells) const
{
	using namespace RafTerrainNoise;

	if (!Settings.bCaves)
	{
		return FarFromCaves;
	}

	// tunnels narrow to an end over Cave End Length where they reach Cave Min Depth, and go on without end below it
	const double Depth = GroundHeight - Position.Z;
	const double Band = CaveStep(Depth, Settings.CaveMinDepth - Settings.CaveEndLength, Settings.CaveMinDepth);
	if (Band <= 0.0)
	{
		return FarFromCaves;
	}

	// Noise bends the tunnels: the cells are looked up at a displaced point. Flat cells bend less up and down.
	const FVector Noise = Position / Settings.CaveTurnDistance;
	const double Bend = Settings.CaveMeander * Settings.CaveCellSize;
	const FVector Bent = Position + FVector(
		Bend * Perlin3D(CaveBendSeed, Noise.X, Noise.Y, Noise.Z),
		Bend * Perlin3D(CaveBendSeed + 1, Noise.X, Noise.Y, Noise.Z),
		Bend * (Settings.CaveCellHeight / Settings.CaveCellSize) * Perlin3D(CaveBendSeed + 2, Noise.X, Noise.Y, Noise.Z));

	// the nearest cell points, nearest first, relative to the bent point so the edge math keeps its precision
	const int64 CellX = FMath::FloorToInt64(Bent.X / Settings.CaveCellSize);
	const int64 CellY = FMath::FloorToInt64(Bent.Y / Settings.CaveCellSize);
	const int64 CellZ = FMath::FloorToInt64(Bent.Z / Settings.CaveCellHeight);
	FVector Nearest[CaveNearestPoints];
	double NearestSquared[CaveNearestPoints];
	bool NearestHollow[CaveNearestPoints];
	int32 NearestCount = 0;
	for (int64 OffsetZ = -CaveVerticalReach; OffsetZ <= CaveVerticalReach; ++OffsetZ)
	{
		for (int64 OffsetY = -1; OffsetY <= 1; ++OffsetY)
		{
			for (int64 OffsetX = -1; OffsetX <= 1; ++OffsetX)
			{
				FVector Point;
				bool bHollow = false;
				if (!GetCellPoint(CellX + OffsetX, CellY + OffsetY, CellZ + OffsetZ, Cells, Point, bHollow))
				{
					continue;
				}
				const FVector Relative = Point - Bent;
				const double Squared = Relative.SizeSquared();
				if (NearestCount == CaveNearestPoints && Squared >= NearestSquared[CaveNearestPoints - 1])
				{
					continue;
				}
				int32 Slot = NearestCount < CaveNearestPoints ? NearestCount++ : CaveNearestPoints - 1;
				while (Slot > 0 && Squared < NearestSquared[Slot - 1])
				{
					NearestSquared[Slot] = NearestSquared[Slot - 1];
					Nearest[Slot] = Nearest[Slot - 1];
					NearestHollow[Slot] = NearestHollow[Slot - 1];
					--Slot;
				}
				NearestSquared[Slot] = Squared;
				Nearest[Slot] = Relative;
				NearestHollow[Slot] = bHollow;
			}
		}
	}

	// the tunnels follow the edges where three cells meet, and hollow cells are open right up to their faces
	const double EdgeDistance = GetNearestEdgeDistance(Nearest, NearestCount, FarFromCaves);
	const double HollowDistance = GetHollowDistance(Nearest, NearestHollow, NearestCount, FarFromCaves);
	if (EdgeDistance >= FarFromCaves && HollowDistance >= FarFromCaves)
	{
		return FarFromCaves;
	}

	// the width changes smoothly along the tunnels
	const FVector WidthNoise = Bent / Settings.CaveTurnDistance;
	const double Width = FMath::Clamp(0.5 + 0.5 * Perlin3D(CaveWidthSeed, WidthNoise.X, WidthNoise.Y, WidthNoise.Z), 0.0, 1.0);
	const double Radius = FMath::Lerp(static_cast<double>(Settings.CaveMinRadius), static_cast<double>(Settings.CaveMaxRadius), Width) * Band;

	// Noise folded at zero has a sharp crease there, which stands out of the wall as a ridge, and a second layer half as
	// wide adds smaller crags. It's looked up at the unbent point, so the ridges stay fixed in the rock. Scaling with the
	// radius keeps narrow tunnels open and tapers the ridges where tunnels narrow to an end.
	double Ridges = 0.0;
	if (Settings.CaveWallRoughness > 0.0f)
	{
		const FVector RidgeNoise = Position / Settings.CaveWallRidgeSize;
		const double Large = 1.0 - 2.0 * FMath::Abs(Perlin3D(CaveRidgeSeed, RidgeNoise.X, RidgeNoise.Y, RidgeNoise.Z));
		const double Small = 1.0 - 2.0 * FMath::Abs(Perlin3D(CaveRidgeSeed + 1, 2.0 * RidgeNoise.X, 2.0 * RidgeNoise.Y, 2.0 * RidgeNoise.Z));
		Ridges = Large + 0.5 * Small;
	}
	const double Tunnel = EdgeDistance < FarFromCaves
		? EdgeDistance - Radius + Settings.CaveWallRoughness * Radius * Ridges / 1.5
		: FarFromCaves;
	if (HollowDistance >= FarFromCaves)
	{
		return Tunnel;
	}

	// A roof of rock stays between hollow cells and the ground, at least as deep as the caves begin. The walls and
	// the roof get the ridges of the widest tunnels.
	const double Roof = FMath::Max(static_cast<double>(Settings.CaveHollowCellRoof), static_cast<double>(Settings.CaveMinDepth));
	const double Hollow = FMath::Max(HollowDistance, Roof - Depth)
		+ Settings.CaveWallRoughness * static_cast<double>(Settings.CaveMaxRadius) * Ridges / 1.5;

	// a smooth union, so tunnels open into hollow cells through rounded mouths
	return SmoothMin(Tunnel, Hollow, Settings.CaveHollowMouthRounding * Radius);
}

double FRafTerrainField::GetDensity(const FVector& Position, double GroundHeight, double CaveDistance) const
{
	const double Ground = GroundHeight - Position.Z;

	// rock is where the point is both below the ground and outside every tunnel
	return RafTerrainNoise::SmoothMin(Ground, CaveDistance, Settings.CaveEdgeRounding);
}
