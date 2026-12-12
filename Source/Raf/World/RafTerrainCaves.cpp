#include "RafTerrainCaves.h"
#include "RafTerrainNoise.h"
#include "RafVoronoiCell.h"
#include "Raf.h"

namespace RafTerrainCavesPrivate
{
	/**
	 *  Slack taken off each segment's bound, far more than rounding in the distances can ever reach, so no segment a
	 *  lookup skips could have been nearer than the one it found
	 */
	constexpr double SegmentBoundSlack = 10.0;

	/** Returns 0 below Low, 1 above High, and a smooth step between; a hard step when they're equal */
	double CaveStep(double Value, double Low, double High)
	{
		if (High <= Low)
		{
			return Value >= High ? 1.0 : 0.0;
		}
		return FMath::SmoothStep(Low, High, Value);
	}
}

FRafTerrainCaves::FRafTerrainCaves(const FRafTerrainSettings& InSettings, uint64 BaseSeed, TFunction<double(double, double)> GroundHeight)
	: Settings(InSettings)
	, Sites(InSettings, BaseSeed)
	, Megastructures(InSettings, Sites, *this, MoveTemp(GroundHeight), RafTerrainNoise::Mix(BaseSeed + 11))
	, CaveCells(Sites)
	, CaveGraph(CaveCells, InSettings.CaveEdgeEraseChance, RafTerrainNoise::Mix(BaseSeed + 10))
{
	using namespace RafTerrainNoise;
	CaveBendSeed = Mix(BaseSeed + 5);
	CaveWidthSeed = Mix(BaseSeed + 6);
	CaveRidgeSeed = Mix(BaseSeed + 8);

	// The sites' last stage hollows each room's cell, so it reads the plan, which reads only their earlier stages. Nothing
	// has built a site yet: every layer builds its pieces only when asked.
	Sites.SetMegastructures(Megastructures);
}

double FRafTerrainCaves::GetBand(double Depth) const
{
	using namespace RafTerrainCavesPrivate;

	// tunnels narrow to an end over Cave End Length where they reach Cave Min Depth, and go on without end below it
	return CaveStep(Depth, Settings.CaveMinDepth - Settings.CaveEndLength, Settings.CaveMinDepth);
}

FVector FRafTerrainCaves::GetBentPosition(const FVector& Position) const
{
	using namespace RafTerrainNoise;

	// Noise bends the tunnels: the cells are looked up at a displaced point. Flat cells bend less up and down.
	const FVector Noise = Position / Settings.CaveTurnDistance;
	const double Bend = Settings.CaveMeander * Settings.CaveCellSize;
	return Position + FVector(
		Bend * Perlin3D(CaveBendSeed, Noise.X, Noise.Y, Noise.Z),
		Bend * Perlin3D(CaveBendSeed + 1, Noise.X, Noise.Y, Noise.Z),
		Bend * (Settings.CaveCellHeight / Settings.CaveCellSize) * Perlin3D(CaveBendSeed + 2, Noise.X, Noise.Y, Noise.Z));
}

FVector FRafTerrainCaves::GetBendBound() const
{
	const double Bend = static_cast<double>(Settings.CaveMeander) * Settings.CaveCellSize * NoiseBound;
	return FVector(Bend, Bend, Bend * Settings.CaveCellHeight / Settings.CaveCellSize);
}

double FRafTerrainCaves::GetEdgeReach() const
{
	// The walls stand Radius from the edge, less the ridges, which stay above 1.5 (1 - 2 NoiseBound), and the radius
	// stays within Cave Max Radius. So an edge farther than this leaves the tunnel distance above TunnelCap.
	return TunnelCap + static_cast<double>(Settings.CaveMaxRadius) * (1.0 + Settings.CaveWallRoughness * (2.0 * NoiseBound - 1.0));
}

double FRafTerrainCaves::Compose(const FVector& Position, const FVector& Bent, double Depth, double Band, double EdgeDistance, double HollowDistance, ERafCaveTerm* OutTerm) const
{
	using namespace RafTerrainNoise;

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
	const double Tunnel = EdgeDistance - Radius + Settings.CaveWallRoughness * Radius * Ridges / 1.5;
	if (HollowDistance >= FarFromCaves)
	{
		if (OutTerm)
		{
			*OutTerm = ERafCaveTerm::Tunnel;
		}
		return Tunnel;
	}

	// A roof of rock stays between hollow cells and the ground, at least as deep as the caves begin. The walls and
	// the roof get the ridges of the widest tunnels.
	const double Roof = FMath::Max(static_cast<double>(Settings.CaveHollowCellRoof), static_cast<double>(Settings.CaveMinDepth));
	const double Hollow = FMath::Max(HollowDistance, Roof - Depth)
		+ Settings.CaveWallRoughness * static_cast<double>(Settings.CaveMaxRadius) * Ridges / 1.5;

	// a smooth union, so tunnels open into hollow cells through rounded mouths
	if (OutTerm)
	{
		*OutTerm = Tunnel <= Hollow ? ERafCaveTerm::Tunnel : ERafCaveTerm::Hall;
	}
	return SmoothMin(Tunnel, Hollow, Settings.CaveHollowMouthRounding * Radius);
}

void FRafTerrainCaves::GatherGraph(const FVector& Min, const FVector& Max, FGraphCells& OutGraph) const
{
	OutGraph = FGraphCells();
	OutGraph.Min = Min;
	OutGraph.Max = Max;
	if (!Settings.bCaves)
	{
		return;
	}

	// every lookup in the box is bent into this one
	const FVector Bend = GetBendBound();
	const FVector BentMin = Min - Bend;
	const FVector BentMax = Max + Bend;
	const FVector Center = (BentMin + BentMax) * 0.5;
	const double HalfDiagonal = FVector::Dist(BentMax, Center);

	// A bent point's nearest site is no farther from it than the center's nearest is from the center, plus the way
	// between them, so it lies within HallRadius of the center. An edge within EdgeReach of a bent point borders cells
	// that reach within EdgeReach of it, so their sites lie within twice EdgeReach of it plus its nearest site's distance.
	// A box that can't be gathered stays ungathered, so its lookups say there are no caves rather than solid rock. Only
	// boxes far bigger than a chunk get here, or settings whose cells are tiny next to their tunnels' reach.
	FRafCaveSites::FCellSite Nearest;
	if (!Sites.FindNearest(Center, CaveCells.GetMaxReach(), Nearest))
	{
		ReportRefusedGather(FString::Printf(TEXT("found no cave site within %.0f m"), CaveCells.GetMaxReach() / 100.0), Min, Max);
		return;
	}
	const double HallRadius = FVector::Dist(Nearest.Site.Point, Center) + 2.0 * HalfDiagonal;
	const double EdgeReach = GetEdgeReach();
	TArray<FRafCaveSites::FCellSite> Near;
	if (!Sites.GetSitesWithin(Center, 2.0 * EdgeReach + HallRadius, Near))
	{
		ReportRefusedGather(FString::Printf(TEXT("would read more than %lld lattice cells"), FRafCaveSites::MaxRangeCells), Min, Max);
		return;
	}

	const FBox Reached(BentMin - FVector(EdgeReach), BentMax + FVector(EdgeReach));
	for (const FRafCaveSites::FCellSite& Site : Near)
	{
		if (!Site.Site.bHasPoint)
		{
			continue;
		}

		// each edge once, from the site that owns it, if it carves and can come within reach of the bent box
		const TSharedRef<const FRafCaveGraph::FNode> Node = CaveGraph.GetNode(Site.Cell);
		for (const FRafCaveGraph::FEdge& Edge : Node->Edges)
		{
			if (!Edge.bErased && FBox(Edge.Ends[0].ComponentMin(Edge.Ends[1]), Edge.Ends[0].ComponentMax(Edge.Ends[1])).Intersect(Reached))
			{
				FGraphCells::FSegment& Segment = OutGraph.Edges.AddDefaulted_GetRef();
				Segment.Start = Edge.Ends[0];
				Segment.End = Edge.Ends[1];
			}
		}

		// the sites that can be nearest, with their faces to cells of the other kind
		if (FVector::Dist(Site.Site.Point, Center) <= HallRadius)
		{
			const TSharedRef<const FRafCaveCells::FCell> Cell = CaveCells.GetCell(Site.Cell);
			FGraphCells::FSite& Added = OutGraph.Sites.AddDefaulted_GetRef();
			Added.Point = Cell->Point;
			Added.Cell = Cell->Site;
			Added.bHollow = Cell->bHollow;
			Added.FirstFace = OutGraph.Faces.Num();
			for (const FRafCaveCells::FNeighbour& Neighbour : Cell->Neighbours)
			{
				if (Neighbour.bHollow != Cell->bHollow)
				{
					OutGraph.Faces.Add(Neighbour.Point);
				}
			}
			Added.FaceCount = OutGraph.Faces.Num() - Added.FirstFace;
		}
	}

	// A pocket farther than EdgeReach from every point of the box is farther than the caves ever measure there, so it
	// can't come nearest. Pockets are measured in the world, so the box isn't bent.
	const double PocketReach = EdgeReach + RafTerrainCavesPrivate::SegmentBoundSlack;
	if (!Megastructures.GatherPockets(FBox(Min - FVector(PocketReach), Max + FVector(PocketReach)), OutGraph.Pockets))
	{
		ReportRefusedGather(FString::Printf(TEXT("would read more than %lld megastructure regions"), FRafMegastructurePlan::MaxRegionsAtOnce), Min, Max);
		OutGraph = FGraphCells();
		OutGraph.Min = Min;
		OutGraph.Max = Max;
		return;
	}

	SortByBound(OutGraph.Edges, Center, HalfDiagonal);
	OutGraph.bGathered = true;
}

void FRafTerrainCaves::FilterGraph(const FGraphCells& Whole, const FVector& Min, const FVector& Max, FGraphCells& OutGraph) const
{
	// a box outside Whole's could need what Whole left out, so it's gathered on its own
	if (Min.X < Whole.Min.X || Min.Y < Whole.Min.Y || Min.Z < Whole.Min.Z || Max.X > Whole.Max.X || Max.Y > Whole.Max.Y || Max.Z > Whole.Max.Z)
	{
		if (!bReportedOutsideFilter.exchange(true))
		{
			UE_LOG(LogRaf, Warning, TEXT("A box of cave lookups from (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f) reaches outside the cave graph it was to be filtered from, so it was gathered on its own. Later boxes don't report this again."),
				Min.X, Min.Y, Min.Z, Max.X, Max.Y, Max.Z);
		}
		GatherGraph(Min, Max, OutGraph);
		return;
	}

	OutGraph.Edges.Reset();
	OutGraph.Sites.Reset();
	OutGraph.Faces.Reset();
	OutGraph.Pockets.Reset();
	OutGraph.Min = Min;
	OutGraph.Max = Max;
	OutGraph.bGathered = Whole.bGathered;
	if (!Whole.bGathered)
	{
		return;
	}

	// GatherGraph's bounds for the smaller box. Its bent points lie in Whole's bent box, so Whole holds every edge
	// within reach of them, and the nearest site of each.
	const FVector Bend = GetBendBound();
	const FVector BentMin = Min - Bend;
	const FVector BentMax = Max + Bend;
	const FVector Center = (BentMin + BentMax) * 0.5;
	const double HalfDiagonal = FVector::Dist(BentMax, Center);
	const double EdgeReach = GetEdgeReach();
	const FBox Reached(BentMin - FVector(EdgeReach), BentMax + FVector(EdgeReach));
	for (const FGraphCells::FSegment& Segment : Whole.Edges)
	{
		if (FBox(Segment.Start.ComponentMin(Segment.End), Segment.Start.ComponentMax(Segment.End)).Intersect(Reached))
		{
			OutGraph.Edges.Add(Segment);
		}
	}
	SortByBound(OutGraph.Edges, Center, HalfDiagonal);

	// GatherGraph's pockets for the smaller box, which Whole holds since the box lies inside Whole's
	const double PocketReach = EdgeReach + RafTerrainCavesPrivate::SegmentBoundSlack;
	const FBox PocketBox(Min - FVector(PocketReach), Max + FVector(PocketReach));
	for (const FRafMegastructurePlan::FPocket& Pocket : Whole.Pockets)
	{
		if (FBox(Pocket.Center - Pocket.HalfSize, Pocket.Center + Pocket.HalfSize).Intersect(PocketBox))
		{
			OutGraph.Pockets.Add(Pocket);
		}
	}

	// The center needn't be a bent point of Whole's box, so its nearest in Whole may be farther than its true nearest.
	// That only widens the radius, which keeps every site a bent point of this box can be nearest to.
	const FGraphCells::FSite* const Nearest = FindNearestSite(Whole, Center);
	if (!Nearest)
	{
		return;
	}
	const double HallRadius = FVector::Dist(Nearest->Point, Center) + 2.0 * HalfDiagonal;
	for (const FGraphCells::FSite& Site : Whole.Sites)
	{
		if (FVector::Dist(Site.Point, Center) <= HallRadius)
		{
			FGraphCells::FSite& Added = OutGraph.Sites.Add_GetRef(Site);
			Added.FirstFace = OutGraph.Faces.Num();
			OutGraph.Faces.Append(Whole.Faces.GetData() + Site.FirstFace, Site.FaceCount);
		}
	}
}

void FRafTerrainCaves::SortByBound(TArray<FGraphCells::FSegment>& Edges, const FVector& Center, double HalfDiagonal)
{
	using namespace RafTerrainCavesPrivate;

	// a bent point lies within HalfDiagonal of the center, so it's no nearer a segment than the center is, less that
	for (FGraphCells::FSegment& Segment : Edges)
	{
		const double FromCenter = FVector::Dist(FMath::ClosestPointOnSegment(Center, Segment.Start, Segment.End), Center);
		Segment.Bound = FMath::Max(FromCenter - HalfDiagonal - SegmentBoundSlack, 0.0);
	}
	Edges.Sort([](const FGraphCells::FSegment& A, const FGraphCells::FSegment& B) { return A.Bound < B.Bound; });
}

const FRafTerrainCaves::FGraphCells::FSite* FRafTerrainCaves::FindNearestSite(const FGraphCells& Graph, const FVector& Point)
{
	const FGraphCells::FSite* Nearest = nullptr;
	double NearestSquared = 0.0;
	for (const FGraphCells::FSite& Site : Graph.Sites)
	{
		const double Squared = FVector::DistSquared(Site.Point, Point);
		if (!Nearest || Squared < NearestSquared || (Squared == NearestSquared && FRafVoronoiCell::IsIdLess(Site.Cell, Nearest->Cell)))
		{
			Nearest = &Site;
			NearestSquared = Squared;
		}
	}
	return Nearest;
}

void FRafTerrainCaves::ReportRefusedGather(const FString& Reason, const FVector& Min, const FVector& Max) const
{
	if (!bReportedRefusedGather.exchange(true))
	{
		UE_LOG(LogRaf, Warning, TEXT("The cave graph near the box from (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f) wasn't gathered: the search %s. Lookups there find no caves. Later boxes don't report this again."),
			Min.X, Min.Y, Min.Z, Max.X, Max.Y, Max.Z, *Reason);
	}
}

double FRafTerrainCaves::GetDistance(const FVector& Position, double GroundHeight, const FGraphCells& Graph, ERafCaveTerm* OutTerm) const
{
	if (OutTerm)
	{
		*OutTerm = ERafCaveTerm::None;
	}
	if (!Settings.bCaves || !Graph.bGathered)
	{
		return FarFromCaves;
	}

	const double Depth = GroundHeight - Position.Z;
	const double Band = GetBand(Depth);
	if (Band <= 0.0)
	{
		return FarFromCaves;
	}
	const FVector Bent = GetBentPosition(Position);

	// The nearest edge as a capsule, measured as far as it counts, relative to the bent point for precision. The edges
	// come nearest bound first, so once a bound is past the nearest found, no edge left can be nearer.
	const double EdgeReach = GetEdgeReach();
	double EdgeSquared = EdgeReach * EdgeReach;
	for (const FGraphCells::FSegment& Segment : Graph.Edges)
	{
		if (Segment.Bound * Segment.Bound >= EdgeSquared)
		{
			break;
		}
		const FVector Start = Segment.Start - Bent;
		const FVector Along = Segment.End - Segment.Start;
		const double LengthSquared = Along.SizeSquared();
		const double Fraction = LengthSquared > 0.0 ? FMath::Clamp(-FVector::DotProduct(Start, Along) / LengthSquared, 0.0, 1.0) : 0.0;
		EdgeSquared = FMath::Min(EdgeSquared, (Start + Along * Fraction).SizeSquared());
	}
	const double EdgeDistance = FMath::Sqrt(EdgeSquared);

	// the nearest site, the lowest ID winning a tie as the cells do
	const FGraphCells::FSite* const Nearest = FindNearestSite(Graph, Bent);

	// Its faces with cells of the other kind, the planes halfway to its true face neighbours: negative inside a hollow
	// cell, positive in a solid one, and Far or -Far when it has no neighbour of the other kind
	double HollowDistance = FarFromCaves;
	if (Nearest)
	{
		const FVector Own = Nearest->Point - Bent;
		const double OwnSquared = Own.SizeSquared();
		double NearestFace = FarFromCaves;
		for (int32 Face = Nearest->FirstFace; Face < Nearest->FirstFace + Nearest->FaceCount; ++Face)
		{
			const FVector Other = Graph.Faces[Face] - Bent;
			const double Separation = FVector::Dist(Own, Other);
			if (Separation > 0.0)
			{
				NearestFace = FMath::Min(NearestFace, (Other.SizeSquared() - OwnSquared) / (2.0 * Separation));
			}
		}
		HollowDistance = Nearest->bHollow ? -NearestFace : NearestFace;
	}

	double Distance = Compose(Position, Bent, Depth, Band, EdgeDistance, HollowDistance, OutTerm);

	// The megastructures' pockets, measured in the world, so their walls stay flat and their floors level. Compose never
	// gives more than EdgeReach, and Graph holds every pocket within that of its box, so the box makes no difference.
	for (const FRafMegastructurePlan::FPocket& Pocket : Graph.Pockets)
	{
		const double PocketDistance = FRafMegastructurePlan::GetPocketDistance(Position, Pocket);
		if (PocketDistance < Distance)
		{
			Distance = PocketDistance;
			if (OutTerm)
			{
				*OutTerm = ERafCaveTerm::Megastructure;
			}
		}
	}
	return Distance;
}
