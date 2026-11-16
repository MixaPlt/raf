#include "RafCaveGraph.h"
#include "RafCaveCells.h"
#include "RafTerrainNoise.h"
#include "RafVoronoiCell.h"
#include "Misc/Crc.h"

namespace RafCaveGraphPrivate
{
	/** One side of an edge in a cell: a vertex the edge between neighbours Low and High ends at, and that vertex's third neighbour */
	struct FSide
	{
		int32 Low = 0;
		int32 High = 0;
		int32 Vertex = 0;
		int32 Fourth = 0;
	};

	/**
	 *  Sets OutPoint to where the line of points equally far from A, B and C passes Reach from them, on the side
	 *  Toward points to, and returns false when the line never comes that near
	 */
	bool GetCutPoint(const FVector& A, const FVector& B, const FVector& C, const FVector& Toward, double Reach, FVector& OutPoint)
	{
		const FVector U = B - A;
		const FVector V = C - A;
		const FVector Normal = FVector::CrossProduct(U, V);
		const double NormalSquared = Normal.SizeSquared();
		if (NormalSquared <= 0.0)
		{
			return false;
		}

		// the line passes through the three's circumcenter, square to their plane
		const FVector Center = A + FVector::CrossProduct(U.SizeSquared() * V - V.SizeSquared() * U, Normal) / (2.0 * NormalSquared);
		const double Remaining = Reach * Reach - FVector::DistSquared(Center, A);
		if (Remaining <= 0.0)
		{
			return false;
		}
		const FVector Direction = Normal / FMath::Sqrt(NormalSquared);
		const double Side = FVector::DotProduct(Toward, Direction) >= 0.0 ? 1.0 : -1.0;
		OutPoint = Center + Direction * (Side * FMath::Sqrt(Remaining));
		return true;
	}

	/** Returns a hash of an edge's three sites, in the order every cell that has the edge gives them: owner, then by ID */
	uint64 HashEdge(uint64 Seed, const FInt64Vector (&Sites)[3])
	{
		uint64 Hash = Seed;
		for (const FInt64Vector& Site : Sites)
		{
			Hash = RafTerrainNoise::Mix(Hash ^ RafTerrainNoise::HashPoint(Seed, Site.X, Site.Y, Site.Z));
		}
		return Hash;
	}

	/** Folds a vector into Hash, component by component */
	uint32 FoldVector(const FVector& Value, uint32 Hash)
	{
		const double Components[3] = { Value.X, Value.Y, Value.Z };
		return FCrc::MemCrc32(Components, sizeof(Components), Hash);
	}

	/** Folds an ID into Hash, component by component */
	uint32 FoldId(const FInt64Vector& Value, uint32 Hash)
	{
		const int64 Components[3] = { Value.X, Value.Y, Value.Z };
		return FCrc::MemCrc32(Components, sizeof(Components), Hash);
	}
}

FRafCaveGraph::FRafCaveGraph(const FRafCaveCells& InCells, double InEraseChance, uint64 InEraseSeed)
	: Cells(InCells)
	, EraseChance(InEraseChance)
	, EraseSeed(InEraseSeed)
	, Nodes(MaxBytes)
{
}

TSharedRef<const FRafCaveGraph::FNode> FRafCaveGraph::GetNode(const FInt64Vector& Site) const
{
	return Nodes.Get(Site, [this, &Site]() { return BuildNode(Site); });
}

TSharedRef<const FRafCaveGraph::FNode> FRafCaveGraph::BuildNode(const FInt64Vector& Site) const
{
	using namespace RafCaveGraphPrivate;

	const TSharedRef<FNode> Node = MakeShared<FNode>();
	Node->Site = Site;
	const TSharedRef<const FRafCaveCells::FCell> Cell = Cells.GetCell(Site);
	Node->Point = Cell->Point;
	Node->bHasPoint = Cell->bHasPoint;
	Node->bHollow = Cell->bHollow;

	// Edges: each pair of neighbours next to each other at a vertex borders an edge of the cell, and each edge borders
	// two vertices. Only the edges this site owns, being the lowest of their three, are kept.
	TArray<FSide> Sides;
	const TArray<FRafCaveCells::FNeighbour>& Neighbours = Cell->Neighbours;
	for (int32 VertexIndex = 0; VertexIndex < Cell->Vertices.Num(); ++VertexIndex)
	{
		const FRafCaveCells::FVertex& Vertex = Cell->Vertices[VertexIndex];
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const int32 First = Vertex.Neighbours[Corner];
			const int32 Second = Vertex.Neighbours[(Corner + 1) % 3];
			if (FRafVoronoiCell::IsIdLess(Site, Neighbours[First].Site) && FRafVoronoiCell::IsIdLess(Site, Neighbours[Second].Site))
			{
				FSide& Side = Sides.AddDefaulted_GetRef();
				Side.Low = FMath::Min(First, Second);
				Side.High = FMath::Max(First, Second);
				Side.Vertex = VertexIndex;
				Side.Fourth = Vertex.Neighbours[(Corner + 2) % 3];
			}
		}
	}
	// neighbours are sorted by ID, so by index is by ID: each edge's two sides together, the lower fourth site first
	Sides.Sort([](const FSide& A, const FSide& B)
	{
		return A.Low != B.Low ? A.Low < B.Low : (A.High != B.High ? A.High < B.High : A.Fourth < B.Fourth);
	});

	const double MaxReach = Cells.GetMaxReach();
	for (int32 Start = 0; Start < Sides.Num();)
	{
		int32 End = Start + 1;
		while (End < Sides.Num() && Sides[End].Low == Sides[Start].Low && Sides[End].High == Sides[Start].High)
		{
			++End;
		}
		const FSide& FirstSide = Sides[Start];
		const FRafCaveCells::FNeighbour& Second = Neighbours[FirstSide.Low];
		const FRafCaveCells::FNeighbour& Third = Neighbours[FirstSide.High];

		FEdge Edge;
		Edge.Sites[0] = Site;
		Edge.Sites[1] = Second.Site;
		Edge.Sites[2] = Third.Site;
		Edge.HollowCount = static_cast<uint8>((Cell->bHollow ? 1 : 0) + (Second.bHollow ? 1 : 0) + (Third.bHollow ? 1 : 0));

		// An end is a junction when it lies within Max Reach, measured from the lowest of its four sites as every cell
		// would. Past it, or missing where a truncated cell left out a vertex, the end is cut at Max Reach.
		int32 JunctionCount = 0;
		FVector CutToward[2];
		int32 CutCount = 0;
		for (int32 Index = Start; Index < End && Index < Start + 2; ++Index)
		{
			const FSide& Side = Sides[Index];
			const FRafCaveCells::FNeighbour& Fourth = Neighbours[Side.Fourth];
			const FVector& Position = Cell->Vertices[Side.Vertex].Position;
			const FVector& Lowest = FRafVoronoiCell::IsIdLess(Fourth.Site, Site) ? Fourth.Point : Cell->Point;
			if (FVector::Dist(Position, Lowest) <= MaxReach)
			{
				Edge.Ends[JunctionCount] = Position;
				Edge.EndSites[JunctionCount] = Fourth.Site;
				++JunctionCount;
			}
			else
			{
				CutToward[CutCount++] = Position;
			}
		}
		if (End - Start == 1)
		{
			// The other end is missing. The edge runs away from the fourth site of the end it has: along it, that site
			// grows farther than the edge's own three.
			CutToward[CutCount++] = Cell->Point - Neighbours[FirstSide.Fourth].Point;
		}
		bool bKeep = JunctionCount > 0;
		for (int32 Cut = 0; Cut < CutCount && bKeep; ++Cut)
		{
			// a missing end's direction is already a direction; a far end's is from the edge's middle to it
			const bool bDirection = End - Start == 1 && Cut == CutCount - 1;
			const FVector Toward = bDirection ? CutToward[Cut] : CutToward[Cut] - Cell->Point;
			const int32 Slot = JunctionCount + Cut;
			bKeep = Slot < 2 && GetCutPoint(Cell->Point, Second.Point, Third.Point, Toward, MaxReach, Edge.Ends[Slot]);
			Edge.EndSites[Slot] = Site;
			Edge.CutEnds |= static_cast<uint8>(1 << Slot);
		}
		if (bKeep && JunctionCount + CutCount == 2)
		{
			// Erase edges: decided from the edge's sites alone, so the one owner decides as any cell would. ToUnit stays
			// below 1, so a chance of 1 erases every edge.
			Edge.bErased = EraseChance > 0.0 && RafTerrainNoise::ToUnit(HashEdge(EraseSeed, Edge.Sites)) < EraseChance;
			Node->Edges.Add(Edge);
		}
		Start = End;
	}

	Node->Hash = HashNode(*Node);
	return Node;
}

uint32 FRafCaveGraph::HashNode(const FNode& Node)
{
	using namespace RafCaveGraphPrivate;

	uint32 Hash = FoldId(Node.Site, 0);
	Hash = FoldVector(Node.Point, Hash);
	const uint8 Flags = (Node.bHasPoint ? 1 : 0) | (Node.bHollow ? 2 : 0);
	Hash = FCrc::MemCrc32(&Flags, sizeof(Flags), Hash);
	for (const FEdge& Edge : Node.Edges)
	{
		for (const FInt64Vector& EdgeSite : Edge.Sites)
		{
			Hash = FoldId(EdgeSite, Hash);
		}
		for (int32 End = 0; End < 2; ++End)
		{
			Hash = FoldVector(Edge.Ends[End], Hash);
			Hash = FoldId(Edge.EndSites[End], Hash);
		}
		const uint8 Tags[3] = { Edge.CutEnds, Edge.HollowCount, static_cast<uint8>(Edge.bErased ? 1 : 0) };
		Hash = FCrc::MemCrc32(Tags, sizeof(Tags), Hash);
	}
	return Hash;
}

bool FRafCaveGraph::IsSame(const FNode& A, const FNode& B)
{
	if (A.Hash != B.Hash || A.Site != B.Site || A.Point != B.Point || A.bHasPoint != B.bHasPoint || A.bHollow != B.bHollow || A.Edges.Num() != B.Edges.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < A.Edges.Num(); ++Index)
	{
		const FEdge& First = A.Edges[Index];
		const FEdge& Second = B.Edges[Index];
		if (First.CutEnds != Second.CutEnds || First.HollowCount != Second.HollowCount || First.bErased != Second.bErased)
		{
			return false;
		}
		for (int32 Slot = 0; Slot < 3; ++Slot)
		{
			if (First.Sites[Slot] != Second.Sites[Slot])
			{
				return false;
			}
		}
		for (int32 End = 0; End < 2; ++End)
		{
			if (First.Ends[End] != Second.Ends[End] || First.EndSites[End] != Second.EndSites[End])
			{
				return false;
			}
		}
	}
	return true;
}

int32 FRafCaveGraph::Verify(TArray<FString>& OutMismatches) const
{
	const TArray<TPair<FInt64Vector, TSharedRef<const FNode>>> Kept = Nodes.GetAll();
	for (const TPair<FInt64Vector, TSharedRef<const FNode>>& Pair : Kept)
	{
		if (!IsSame(*BuildNode(Pair.Key), *Pair.Value))
		{
			OutMismatches.Add(FString::Printf(TEXT("node (%lld, %lld, %lld)"), Pair.Key.X, Pair.Key.Y, Pair.Key.Z));
		}
	}
	return Kept.Num();
}

FString FRafCaveGraph::GetDetails() const
{
	const TArray<TPair<FInt64Vector, TSharedRef<const FNode>>> Kept = Nodes.GetAll();
	int32 NodeCount = 0;
	int64 Counts[4] = { 0, 0, 0, 0 };
	int64 CutCount = 0;
	int64 ErasedCount = 0;
	double Length = 0.0;
	for (const TPair<FInt64Vector, TSharedRef<const FNode>>& Pair : Kept)
	{
		if (!Pair.Value->bHasPoint)
		{
			continue;
		}
		++NodeCount;
		for (const FEdge& Edge : Pair.Value->Edges)
		{
			++Counts[FMath::Min<int32>(Edge.HollowCount, 3)];
			CutCount += Edge.CutEnds != 0 ? 1 : 0;
			ErasedCount += Edge.bErased ? 1 : 0;
			Length += FVector::Dist(Edge.Ends[0], Edge.Ends[1]);
		}
	}
	const int64 EdgeCount = Counts[0] + Counts[1] + Counts[2] + Counts[3];
	if (NodeCount == 0)
	{
		return FString();
	}
	return FString::Printf(TEXT("The %d kept nodes with a site own %lld edges, %.1f each, %.0f m long on average: %lld through rock, %lld along hall walls and %lld inside halls; %lld are erased and %lld cut at Max Reach."),
		NodeCount, EdgeCount, static_cast<double>(EdgeCount) / NodeCount, EdgeCount > 0 ? Length / EdgeCount / 100.0 : 0.0, Counts[0], Counts[1] + Counts[2], Counts[3], ErasedCount, CutCount);
}
