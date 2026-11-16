#include "RafTerrainCaves.h"
#include "RafTerrainNoise.h"

namespace RafTerrainCavesPrivate
{
	/** Cell points a cave lookup weighs: the nearest few, enough to find every edge near the point and where each one ends */
	constexpr int32 CaveNearestPoints = 5;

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

FRafTerrainCaves::FRafTerrainCaves(const FRafTerrainSettings& InSettings, uint64 BaseSeed)
	: Settings(InSettings)
	, Sites(InSettings, BaseSeed)
{
	using namespace RafTerrainNoise;
	CaveBendSeed = Mix(BaseSeed + 5);
	CaveWidthSeed = Mix(BaseSeed + 6);
	CaveRidgeSeed = Mix(BaseSeed + 8);

	// Flat cells stack closer than they're wide, so a point's nearest cell points can be more than one layer away
	CaveVerticalReach = FMath::Clamp(FMath::CeilToInt32(Settings.CaveCellSize / Settings.CaveCellHeight), 1, 4);
}

bool FRafTerrainCaves::GetCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FCells* Cells, FVector& OutPoint, bool& bOutHollow) const
{
	if (Cells)
	{
		const int64 LocalX = CellX - Cells->FirstX;
		const int64 LocalY = CellY - Cells->FirstY;
		const int64 LocalZ = CellZ - Cells->FirstZ;
		if (LocalX >= 0 && LocalX < Cells->CountX && LocalY >= 0 && LocalY < Cells->CountY && LocalZ >= 0 && LocalZ < Cells->CountZ)
		{
			const FCells::FCell& Cell = Cells->Cells[LocalX + Cells->CountX * (LocalY + Cells->CountY * LocalZ)];
			OutPoint = Cell.Point;
			bOutHollow = Cell.bHollow;
			return Cell.bHasPoint;
		}
	}

	// worked out directly rather than through the sites' cache: a lookup per cell would cost more than the work
	const FRafCaveSites::FSite Site = Sites.BuildSite(FInt64Vector(CellX, CellY, CellZ));
	OutPoint = Site.Point;
	bOutHollow = Site.bHollow;
	return Site.bHasPoint;
}

void FRafTerrainCaves::GatherCells(const FVector& Min, const FVector& Max, FCells& OutCells) const
{
	OutCells = FCells();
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
		OutCells = FCells();
		return;
	}

	OutCells.CountX = static_cast<int32>(CountX);
	OutCells.CountY = static_cast<int32>(CountY);
	OutCells.CountZ = static_cast<int32>(CountZ);
	Sites.GetSites(FInt64Vector(OutCells.FirstX, OutCells.FirstY, OutCells.FirstZ), FIntVector(OutCells.CountX, OutCells.CountY, OutCells.CountZ), OutCells.Cells);
}

double FRafTerrainCaves::GetDistance(const FVector& Position, double GroundHeight, const FCells* Cells) const
{
	using namespace RafTerrainNoise;
	using namespace RafTerrainCavesPrivate;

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
