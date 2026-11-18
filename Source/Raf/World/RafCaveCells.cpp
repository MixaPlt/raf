#include "RafCaveCells.h"
#include "RafCaveSites.h"
#include "Raf.h"
#include "Algo/Sort.h"
#include "Misc/Crc.h"

namespace RafCaveCellsPrivate
{
	/**
	 *  Slack on the window a cell needs, as a share of twice its reach and in centimeters, so rounding in the vertices'
	 *  rough positions never stops a search too soon
	 */
	constexpr double ReachSlack = 1.0e-4;
	constexpr double WindowSlack = 100.0;

	/** The first window of sites a cell reads, in its lattice's larger side. Most cells are done with it or the next. */
	constexpr double FirstWindow = 1.5;

	/** How much a window that wasn't enough widens at least */
	constexpr double WindowGrowth = 1.5;

	/** Folds Value's bytes into Hash */
	template<typename ValueType>
	uint32 Fold(const ValueType& Value, uint32 Hash)
	{
		return FCrc::MemCrc32(&Value, sizeof(Value), Hash);
	}

	/** Folds a vector into Hash, component by component, so padding never counts */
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

	/** Returns whether Cell has a vertex where its site meets A, B and C, at Position to the bit */
	bool HasVertex(const FRafCaveCells::FCell& Cell, const FInt64Vector& A, const FInt64Vector& B, const FInt64Vector& C, const FVector& Position)
	{
		int32 Wanted[3] = { Cell.FindNeighbour(A), Cell.FindNeighbour(B), Cell.FindNeighbour(C) };
		if (Wanted[0] == INDEX_NONE || Wanted[1] == INDEX_NONE || Wanted[2] == INDEX_NONE)
		{
			return false;
		}
		Algo::Sort(Wanted);
		for (const FRafCaveCells::FVertex& Vertex : Cell.Vertices)
		{
			int32 Has[3] = { Vertex.Neighbours[0], Vertex.Neighbours[1], Vertex.Neighbours[2] };
			Algo::Sort(Has);
			if (Has[0] == Wanted[0] && Has[1] == Wanted[1] && Has[2] == Wanted[2])
			{
				return Vertex.Position == Position;
			}
		}
		return false;
	}
}

int32 FRafCaveCells::FCell::FindNeighbour(const FInt64Vector& Id) const
{
	// sorted by ID
	int32 Low = 0;
	int32 High = Neighbours.Num();
	while (Low < High)
	{
		const int32 Middle = Low + (High - Low) / 2;
		if (FRafVoronoiCell::IsIdLess(Neighbours[Middle].Site, Id))
		{
			Low = Middle + 1;
		}
		else
		{
			High = Middle;
		}
	}
	return Low < Neighbours.Num() && Neighbours[Low].Site == Id ? Low : INDEX_NONE;
}

FRafCaveCells::FRafCaveCells(const FRafCaveSites& InSites)
	: Sites(InSites)
	, CellSize(InSites.GetCellSize())
	, CellHeight(InSites.GetCellHeight())
	, Cells(MaxBytes)
{
	// Every lattice cell has a candidate point, so with every point kept no cell could reach past one diagonal. Points
	// that give way leave room for more, and twice is far past what the spacing rule allows.
	MaxReach = 2.0 * FMath::Sqrt(2.0 * CellSize * CellSize + CellHeight * CellHeight);
}

TSharedRef<const FRafCaveCells::FCell> FRafCaveCells::GetCell(const FInt64Vector& Site) const
{
	return Cells.Get(Site, [this, &Site]()
	{
		// Neither should ever happen, so the first of each is logged. Verify's fresh builds don't come through here.
		const TSharedRef<const FCell> Cell = BuildCell(Site);
		if (Cell->ErrorCount > 0 && !bReportedError.exchange(true))
		{
			UE_LOG(LogRaf, Warning, TEXT("Cave cell (%lld, %lld, %lld) came out with %d clipper errors (flat or inside-out vertices made while clipping, or sites that cut every vertex), which exact predicates rule out: a bug in the cell clipper. Later cells don't report this again; raf.World.Verify counts them."),
				Site.X, Site.Y, Site.Z, Cell->ErrorCount);
		}
		if (Cell->bTruncated && !bReportedTruncated.exchange(true))
		{
			UE_LOG(LogRaf, Warning, TEXT("Cave cell (%lld, %lld, %lld) reaches past Max Reach (%.0f m) and was cut off there, so its far vertices aren't exact. Later cells don't report this again; raf.World.Layers counts them."),
				Site.X, Site.Y, Site.Z, MaxReach / 100.0);
		}
		return Cell;
	});
}

TSharedRef<const FRafCaveCells::FCell> FRafCaveCells::BuildCell(const FInt64Vector& Site) const
{
	const TSharedRef<FCell> Cell = MakeShared<FCell>();
	Cell->Site = Site;
	const FRafCaveSites::FSite Own = Sites.BuildSite(Site);
	Cell->Point = Own.Point;
	Cell->bHasPoint = Own.bHasPoint;
	Cell->bHollow = Own.bHollow;
	if (Cell->bHasPoint)
	{
		Clip(*Cell);
	}
	Cell->Hash = HashCell(*Cell);
	return Cell;
}

void FRafCaveCells::Clip(FCell& Cell) const
{
	using namespace RafCaveCellsPrivate;

	FRafVoronoiCell Clipper;
	FRafVoronoiCell::FSite Own;
	Own.Position = Cell.Point;
	Own.Id = Cell.Site;
	Own.Flags = Cell.bHollow ? 1 : 0;
	// the virtual box's faces lie twice Max Reach away, so they never touch what the cell keeps
	Clipper.Reset(Own, 4.0 * MaxReach);

	const double MaxWindow = 2.0 * MaxReach * (1.0 + ReachSlack) + WindowSlack;
	double Window = FMath::Min(FirstWindow * FMath::Max(CellSize, CellHeight), MaxWindow);
	FInt64Vector DoneFirst(0, 0, 0);
	FInt64Vector DoneLast(-1, -1, -1);
	TArray<FRafCaveSites::FSite> Box;
	struct FCandidate
	{
		FRafVoronoiCell::FSite Site;
		double DistanceSquared = 0.0;
	};
	TArray<FCandidate> Candidates;
	bool bCertain = false;
	for (;;)
	{
		// every site within Window of the cell's own lies in these lattice cells
		FInt64Vector First;
		FInt64Vector Last;
		Sites.GetCellRange(Cell.Point, Window, First, Last);
		Sites.GetSites(First, FIntVector(static_cast<int32>(Last.X - First.X + 1), static_cast<int32>(Last.Y - First.Y + 1), static_cast<int32>(Last.Z - First.Z + 1)), Box);

		// the kept sites not read yet, nearest first, so the cell shrinks fast and the far ones are turned away cheaply
		Candidates.Reset();
		int32 Index = 0;
		for (int64 Z = First.Z; Z <= Last.Z; ++Z)
		{
			for (int64 Y = First.Y; Y <= Last.Y; ++Y)
			{
				for (int64 X = First.X; X <= Last.X; ++X)
				{
					const FRafCaveSites::FSite& Site = Box[Index++];
					const bool bRead = X >= DoneFirst.X && X <= DoneLast.X && Y >= DoneFirst.Y && Y <= DoneLast.Y && Z >= DoneFirst.Z && Z <= DoneLast.Z;
					const FInt64Vector Id(X, Y, Z);
					if (bRead || !Site.bHasPoint || Id == Cell.Site)
					{
						continue;
					}
					FCandidate& Candidate = Candidates.AddDefaulted_GetRef();
					Candidate.Site.Position = Site.Point;
					Candidate.Site.Id = Id;
					Candidate.Site.Flags = Site.bHollow ? 1 : 0;
					Candidate.DistanceSquared = FVector::DistSquared(Site.Point, Cell.Point);
				}
			}
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			return A.DistanceSquared != B.DistanceSquared ? A.DistanceSquared < B.DistanceSquared : FRafVoronoiCell::IsIdLess(A.Site.Id, B.Site.Id);
		});
		for (const FCandidate& Candidate : Candidates)
		{
			Clipper.Clip(Candidate.Site);
		}
		Cell.SitesRead += Candidates.Num();
		DoneFirst = First;
		DoneLast = Last;

		// No site farther than twice the farthest vertex can cut the cell, so once the window holds that much the cell
		// is exact, whatever lies beyond. Otherwise widen it, up to the window Max Reach allows.
		const double Needed = 2.0 * Clipper.GetReach() * (1.0 + ReachSlack) + WindowSlack;
		if (!Clipper.HasVirtualNeighbour() && Needed <= Window)
		{
			bCertain = true;
			break;
		}
		if (Window >= MaxWindow)
		{
			break;
		}
		Window = FMath::Min(FMath::Max(Needed, WindowGrowth * Window), MaxWindow);
	}

	// the cell in canonical form, the same whichever order its sites came in
	TArray<FRafVoronoiCell::FSite> Neighbours;
	Clipper.GetCanonical(Neighbours, Cell.Vertices);
	Cell.Neighbours.Reserve(Neighbours.Num());
	for (const FRafVoronoiCell::FSite& Neighbour : Neighbours)
	{
		FNeighbour& Added = Cell.Neighbours.AddDefaulted_GetRef();
		Added.Site = Neighbour.Id;
		Added.Point = Neighbour.Position;
		Added.bHollow = (Neighbour.Flags & 1) != 0;
	}
	Cell.bTruncated = !bCertain;
	Cell.ErrorCount = Clipper.GetErrorCount();
	for (const FVertex& Vertex : Cell.Vertices)
	{
		Cell.Reach = FMath::Max(Cell.Reach, FVector::Dist(Vertex.Position, Cell.Point));
	}
}

uint32 FRafCaveCells::HashCell(const FCell& Cell)
{
	using namespace RafCaveCellsPrivate;

	uint32 Hash = FoldId(Cell.Site, 0);
	Hash = FoldVector(Cell.Point, Hash);
	const uint8 Flags = (Cell.bHasPoint ? 1 : 0) | (Cell.bHollow ? 2 : 0) | (Cell.bTruncated ? 4 : 0);
	Hash = Fold(Flags, Hash);
	for (const FNeighbour& Neighbour : Cell.Neighbours)
	{
		Hash = FoldId(Neighbour.Site, Hash);
		Hash = FoldVector(Neighbour.Point, Hash);
		const uint8 Hollow = Neighbour.bHollow ? 1 : 0;
		Hash = Fold(Hollow, Hash);
	}
	for (const FVertex& Vertex : Cell.Vertices)
	{
		Hash = FCrc::MemCrc32(Vertex.Neighbours, sizeof(Vertex.Neighbours), Hash);
		Hash = FoldVector(Vertex.Position, Hash);
	}
	Hash = Fold(Cell.Reach, Hash);
	Hash = Fold(Cell.SitesRead, Hash);
	return Fold(Cell.ErrorCount, Hash);
}

bool FRafCaveCells::IsSame(const FCell& A, const FCell& B)
{
	if (A.Hash != B.Hash || A.Site != B.Site || A.Point != B.Point || A.bHasPoint != B.bHasPoint || A.bHollow != B.bHollow
		|| A.bTruncated != B.bTruncated || A.Reach != B.Reach || A.SitesRead != B.SitesRead || A.ErrorCount != B.ErrorCount
		|| A.Neighbours.Num() != B.Neighbours.Num() || A.Vertices.Num() != B.Vertices.Num())
	{
		return false;
	}
	for (int32 Index = 0; Index < A.Neighbours.Num(); ++Index)
	{
		const FNeighbour& First = A.Neighbours[Index];
		const FNeighbour& Second = B.Neighbours[Index];
		if (First.Site != Second.Site || First.Point != Second.Point || First.bHollow != Second.bHollow)
		{
			return false;
		}
	}
	for (int32 Index = 0; Index < A.Vertices.Num(); ++Index)
	{
		const FVertex& First = A.Vertices[Index];
		const FVertex& Second = B.Vertices[Index];
		if (First.Neighbours[0] != Second.Neighbours[0] || First.Neighbours[1] != Second.Neighbours[1] || First.Neighbours[2] != Second.Neighbours[2]
			|| First.Position != Second.Position)
		{
			return false;
		}
	}
	return true;
}

int32 FRafCaveCells::Verify(TArray<FString>& OutMismatches) const
{
	using namespace RafCaveCellsPrivate;

	// each kept cell builds the same again
	const TArray<TPair<FInt64Vector, TSharedRef<const FCell>>> Kept = Cells.GetAll();
	for (const TPair<FInt64Vector, TSharedRef<const FCell>>& Pair : Kept)
	{
		if (!IsSame(*BuildCell(Pair.Key), *Pair.Value))
		{
			OutMismatches.Add(FString::Printf(TEXT("cell (%lld, %lld, %lld)"), Pair.Key.X, Pair.Key.Y, Pair.Key.Z));
		}
	}
	return Kept.Num();
}

void FRafCaveCells::CheckAgreement(TArray<FString>& OutProblems) const
{
	using namespace RafCaveCellsPrivate;

	const TArray<TPair<FInt64Vector, TSharedRef<const FCell>>> Kept = Cells.GetAll();
	TMap<FInt64Vector, const FCell*> ByKey;
	ByKey.Reserve(Kept.Num());
	for (const TPair<FInt64Vector, TSharedRef<const FCell>>& Pair : Kept)
	{
		ByKey.Add(Pair.Key, &Pair.Value.Get());
		if (Pair.Value->ErrorCount > 0)
		{
			OutProblems.Add(FString::Printf(TEXT("cell (%lld, %lld, %lld) has %d clipper errors (flat or inside-out vertices made while clipping, or sites that cut every vertex)"), Pair.Key.X, Pair.Key.Y, Pair.Key.Z, Pair.Value->ErrorCount));
		}
	}

	// Cells that share a vertex agree on it: the same four sites, at the same position to the bit. Each kept cell checks
	// its vertices against the kept cells of their other three sites, and each pair that disagrees is named once. A
	// truncated cell's far vertices aren't exact.
	TSet<TPair<FInt64Vector, FInt64Vector>> Disagreeing;
	for (const TPair<FInt64Vector, TSharedRef<const FCell>>& Pair : Kept)
	{
		const FCell& Cell = *Pair.Value;
		if (!Cell.bHasPoint || Cell.bTruncated)
		{
			continue;
		}
		for (const FVertex& Vertex : Cell.Vertices)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FInt64Vector& Other = Cell.Neighbours[Vertex.Neighbours[Corner]].Site;
				const FCell* const* const OtherCell = ByKey.Find(Other);
				if (!OtherCell || (*OtherCell)->bTruncated)
				{
					continue;
				}
				const FInt64Vector& Second = Cell.Neighbours[Vertex.Neighbours[(Corner + 1) % 3]].Site;
				const FInt64Vector& Third = Cell.Neighbours[Vertex.Neighbours[(Corner + 2) % 3]].Site;
				const bool bFirstLower = FRafVoronoiCell::IsIdLess(Cell.Site, Other);
				const TPair<FInt64Vector, FInt64Vector> PairKey(bFirstLower ? Cell.Site : Other, bFirstLower ? Other : Cell.Site);
				if (!HasVertex(**OtherCell, Cell.Site, Second, Third, Vertex.Position) && !Disagreeing.Contains(PairKey))
				{
					Disagreeing.Add(PairKey);
					OutProblems.Add(FString::Printf(TEXT("cells (%lld, %lld, %lld) and (%lld, %lld, %lld) disagree on the vertex they share with (%lld, %lld, %lld) and (%lld, %lld, %lld)"),
						PairKey.Key.X, PairKey.Key.Y, PairKey.Key.Z, PairKey.Value.X, PairKey.Value.Y, PairKey.Value.Z, Second.X, Second.Y, Second.Z, Third.X, Third.Y, Third.Z));
				}
			}
		}
	}
}

FString FRafCaveCells::GetDetails() const
{
	const TArray<TPair<FInt64Vector, TSharedRef<const FCell>>> Kept = Cells.GetAll();
	int32 CellCount = 0;
	int32 TruncatedCount = 0;
	int32 FlawedCount = 0;
	int64 FaceCount = 0;
	int64 VertexCount = 0;
	int64 ReadCount = 0;
	double FarthestReach = 0.0;
	for (const TPair<FInt64Vector, TSharedRef<const FCell>>& Pair : Kept)
	{
		const FCell& Cell = *Pair.Value;
		if (!Cell.bHasPoint)
		{
			continue;
		}
		++CellCount;
		TruncatedCount += Cell.bTruncated ? 1 : 0;
		FlawedCount += Cell.ErrorCount > 0 ? 1 : 0;
		FaceCount += Cell.Neighbours.Num();
		VertexCount += Cell.Vertices.Num();
		ReadCount += Cell.SitesRead;
		FarthestReach = FMath::Max(FarthestReach, Cell.Reach);
	}
	if (CellCount == 0)
	{
		return FString();
	}
	return FString::Printf(TEXT("The %d kept cells with a site have %.1f faces and %.1f vertices each and read %.0f sites each; the farthest vertex lies %.0f m from its site, %d cells reach past %.0f m and are cut off there, and %d had clipper errors."),
		CellCount, static_cast<double>(FaceCount) / CellCount, static_cast<double>(VertexCount) / CellCount, static_cast<double>(ReadCount) / CellCount,
		FarthestReach / 100.0, TruncatedCount, MaxReach / 100.0, FlawedCount);
}
