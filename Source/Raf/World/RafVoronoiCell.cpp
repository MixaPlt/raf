#include "RafVoronoiCell.h"
#include "CompGeom/ExactPredicates.h"

namespace RafVoronoiCellPrivate
{
	/**
	 *  Slack on a vertex's rough distance, as a share of it. The rough positions come from four sites in whatever order
	 *  they came, and their rounding is many orders of magnitude smaller, so a site this much beyond twice the reach is
	 *  certainly too far to cut the cell.
	 */
	constexpr double ReachSlack = 1.0e-4;

	/** Returns the exact orientation of A, B, C and D: positive when D lies below the plane of A, B and C seen counterclockwise */
	double Orient(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
	{
		return UE::Geometry::ExactPredicates::Orient3<double>(A, B, C, D);
	}
}

bool FRafVoronoiCell::IsIdLess(const FInt64Vector& A, const FInt64Vector& B)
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

bool FRafVoronoiCell::IsBefore(const FSite& A, const FSite& B)
{
	if (A.bVirtual != B.bVirtual)
	{
		return B.bVirtual;
	}
	return IsIdLess(A.Id, B.Id);
}

bool FRafVoronoiCell::GetVertexPosition(const FVector& A, const FVector& B, const FVector& C, const FVector& D, FVector& OutPosition)
{
	// relative to A, which keeps the precision; the circumcenter of a tetrahedron from its edge vectors
	const FVector U = B - A;
	const FVector V = C - A;
	const FVector W = D - A;
	const FVector VW = FVector::CrossProduct(V, W);
	const FVector WU = FVector::CrossProduct(W, U);
	const FVector UV = FVector::CrossProduct(U, V);
	const double Denominator = 2.0 * FVector::DotProduct(U, VW);
	if (Denominator == 0.0)
	{
		OutPosition = A;
		return false;
	}
	OutPosition = A + (U.SizeSquared() * VW + V.SizeSquared() * WU + W.SizeSquared() * UV) / Denominator;
	return true;
}

void FRafVoronoiCell::Reset(const FSite& InOwn, double Bound)
{
	using namespace RafVoronoiCellPrivate;

	Own = InOwn;
	Own.bVirtual = false;
	Sites.Reset();
	Triangles.Reset();
	ErrorCount = 0;
	TieCount = 0;

	// six virtual sites, +X, -X, +Y, -Y, +Z and -Z of the own site, whose halfway planes make a box around it
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		for (const double Sign : { 1.0, -1.0 })
		{
			FSite& Virtual = Sites.AddDefaulted_GetRef();
			Virtual.Position = Own.Position;
			Virtual.Position[Axis] += Sign * Bound;
			Virtual.Id = FInt64Vector(Sites.Num() - 1, 0, 0);
			Virtual.bVirtual = true;
		}
	}

	// the box's eight corners, each where three of its faces meet
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const int32 A = (Corner & 1) ? 1 : 0;
		const int32 B = (Corner & 2) ? 3 : 2;
		const int32 C = (Corner & 4) ? 5 : 4;
		if (Orient(Own.Position, Sites[A].Position, Sites[B].Position, Sites[C].Position) > 0.0)
		{
			AddTriangle(A, B, C);
		}
		else
		{
			AddTriangle(A, C, B);
		}
	}

	MaxReachSquared = 0.0;
	for (const FTriangle& Triangle : Triangles)
	{
		MaxReachSquared = FMath::Max(MaxReachSquared, Triangle.ReachSquared);
	}
}

bool FRafVoronoiCell::Clip(const FSite& Site)
{
	using namespace RafVoronoiCellPrivate;

	// a vertex is cut off when the site is nearer it than the own site is, which a site more than twice as far from the
	// own site as the farthest vertex can't be
	const double Reach = 2.0 * GetReach() * (1.0 + ReachSlack);
	if (FVector::DistSquared(Own.Position, Site.Position) > Reach * Reach)
	{
		return false;
	}

	Conflicts.Reset();
	for (int32 Index = 0; Index < Triangles.Num(); ++Index)
	{
		if (IsInConflict(Triangles[Index], Site))
		{
			Conflicts.Add(Index);
		}
	}
	if (Conflicts.IsEmpty())
	{
		return false;
	}
	// the own site is always nearer some vertex than any other site is, so a site can't cut every vertex off
	if (Conflicts.Num() == Triangles.Num())
	{
		++ErrorCount;
		return false;
	}

	// The vertices cut off form one patch of the surface, since the cell is convex. Its rim is the edges of the patch
	// that border a vertex that stays: an edge runs one way in one triangle and back in the triangle across it.
	Rim.Reset();
	for (const int32 Index : Conflicts)
	{
		const FTriangle& Triangle = Triangles[Index];
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			const int32 From = Triangle.Corners[Corner];
			const int32 To = Triangle.Corners[(Corner + 1) % 3];
			bool bInside = false;
			for (int32 Other = 0; Other < Conflicts.Num() && !bInside; ++Other)
			{
				const FTriangle& OtherTriangle = Triangles[Conflicts[Other]];
				for (int32 OtherCorner = 0; OtherCorner < 3 && !bInside; ++OtherCorner)
				{
					bInside = OtherTriangle.Corners[OtherCorner] == To && OtherTriangle.Corners[(OtherCorner + 1) % 3] == From;
				}
			}
			if (!bInside)
			{
				Rim.Emplace(From, To);
			}
		}
	}

	// the patch gives way to a fan of new vertices around the new site, one on each rim edge, wound as the old ones were.
	// From the back, so each swap moves in a triangle that stays.
	for (int32 Position = Conflicts.Num() - 1; Position >= 0; --Position)
	{
		Triangles.RemoveAtSwap(Conflicts[Position], EAllowShrinking::No);
	}
	const int32 NewIndex = Sites.Add(Site);
	for (const TPair<int32, int32>& Edge : Rim)
	{
		AddTriangle(Edge.Key, Edge.Value, NewIndex);
	}

	MaxReachSquared = 0.0;
	for (const FTriangle& Triangle : Triangles)
	{
		MaxReachSquared = FMath::Max(MaxReachSquared, Triangle.ReachSquared);
	}
	return true;
}

bool FRafVoronoiCell::HasVirtualNeighbour() const
{
	for (const FTriangle& Triangle : Triangles)
	{
		for (const int32 Corner : Triangle.Corners)
		{
			if (Sites[Corner].bVirtual)
			{
				return true;
			}
		}
	}
	return false;
}

int32 FRafVoronoiCell::GetCanonical(TArray<FSite>& OutNeighbours, TArray<FVertex>& OutVertices) const
{
	OutNeighbours.Reset();
	OutVertices.Reset();

	// the real sites some vertex still has, sorted by ID
	constexpr int32 Unseen = INDEX_NONE;
	constexpr int32 Seen = INDEX_NONE - 1;
	TArray<int32, TInlineAllocator<64>> Canonical;
	Canonical.Init(Unseen, Sites.Num());
	TArray<int32, TInlineAllocator<64>> Used;
	for (const FTriangle& Triangle : Triangles)
	{
		for (const int32 Corner : Triangle.Corners)
		{
			if (!Sites[Corner].bVirtual && Canonical[Corner] == Unseen)
			{
				Canonical[Corner] = Seen;
				Used.Add(Corner);
			}
		}
	}
	Used.Sort([this](int32 A, int32 B) { return IsBefore(Sites[A], Sites[B]); });
	OutNeighbours.Reserve(Used.Num());
	for (int32 Index = 0; Index < Used.Num(); ++Index)
	{
		Canonical[Used[Index]] = Index;
		OutNeighbours.Add(Sites[Used[Index]]);
	}

	int32 LeftOut = 0;
	OutVertices.Reserve(Triangles.Num());
	for (const FTriangle& Triangle : Triangles)
	{
		if (Sites[Triangle.Corners[0]].bVirtual || Sites[Triangle.Corners[1]].bVirtual || Sites[Triangle.Corners[2]].bVirtual)
		{
			++LeftOut;
			continue;
		}

		// turned so the lowest neighbour comes first, keeping the winding
		const int32 Neighbours[3] = { Canonical[Triangle.Corners[0]], Canonical[Triangle.Corners[1]], Canonical[Triangle.Corners[2]] };
		int32 First = 0;
		First = Neighbours[1] < Neighbours[First] ? 1 : First;
		First = Neighbours[2] < Neighbours[First] ? 2 : First;
		FVertex& Vertex = OutVertices.AddDefaulted_GetRef();
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			Vertex.Neighbours[Corner] = Neighbours[(First + Corner) % 3];
		}

		// placed from the four sites in ID order, the same in all four cells
		const FSite* Four[4] = { &Own, &OutNeighbours[Vertex.Neighbours[0]], &OutNeighbours[Vertex.Neighbours[1]], &OutNeighbours[Vertex.Neighbours[2]] };
		for (int32 Index = 1; Index < 4; ++Index)
		{
			for (int32 Back = Index; Back > 0 && IsBefore(*Four[Back], *Four[Back - 1]); --Back)
			{
				Swap(Four[Back], Four[Back - 1]);
			}
		}
		GetVertexPosition(Four[0]->Position, Four[1]->Position, Four[2]->Position, Four[3]->Position, Vertex.Position);
	}

	OutVertices.Sort([](const FVertex& A, const FVertex& B)
	{
		for (int32 Corner = 0; Corner < 3; ++Corner)
		{
			if (A.Neighbours[Corner] != B.Neighbours[Corner])
			{
				return A.Neighbours[Corner] < B.Neighbours[Corner];
			}
		}
		return false;
	});
	return LeftOut;
}

bool FRafVoronoiCell::IsInConflict(const FTriangle& Triangle, const FSite& Site) const
{
	using namespace RafVoronoiCellPrivate;

	const FSite* const Points[5] = { &Own, &Sites[Triangle.Corners[0]], &Sites[Triangle.Corners[1]], &Sites[Triangle.Corners[2]], &Site };
	const FVector& P0 = Points[0]->Position;
	const FVector& P1 = Points[1]->Position;
	const FVector& P2 = Points[2]->Position;
	const FVector& P3 = Points[3]->Position;
	const FVector& P4 = Points[4]->Position;

	// positive inside the sphere, since the vertex is wound positively
	const double Side = UE::Geometry::ExactPredicates::InSphere3<double>(P0, P1, P2, P3, P4);
	if (Side != 0.0)
	{
		return Side > 0.0;
	}
	++TieCount;

	// Exactly on the sphere. Decided as if each site's lifted coordinate (its squared length, which the sphere test
	// is a determinant of) were raised by its own infinitesimal, the later the site in IsBefore's order the larger, so
	// that no five sites lie on one sphere (Devillers and Teillaud's perturbation, as CGAL does it). The largest raise
	// decides, through its cofactor, the orientation of the other four; when that's zero, the next largest does.
	int32 Order[5] = { 0, 1, 2, 3, 4 };
	for (int32 Index = 1; Index < 5; ++Index)
	{
		for (int32 Back = Index; Back > 0 && IsBefore(*Points[Order[Back - 1]], *Points[Order[Back]]); --Back)
		{
			Swap(Order[Back], Order[Back - 1]);
		}
	}
	for (const int32 Latest : Order)
	{
		double Cofactor = 0.0;
		switch (Latest)
		{
		case 0:
			Cofactor = -Orient(P1, P2, P3, P4);
			break;
		case 1:
			Cofactor = Orient(P0, P2, P3, P4);
			break;
		case 2:
			Cofactor = -Orient(P0, P1, P3, P4);
			break;
		case 3:
			Cofactor = Orient(P0, P1, P2, P4);
			break;
		default:
			// the new site's own raise lifts it off the sphere, outside: its cofactor is minus the vertex's orientation
			return false;
		}
		if (Cofactor != 0.0)
		{
			return Cofactor > 0.0;
		}
	}
	return false;
}

void FRafVoronoiCell::AddTriangle(int32 A, int32 B, int32 C)
{
	using namespace RafVoronoiCellPrivate;

	FTriangle& Triangle = Triangles.AddDefaulted_GetRef();
	Triangle.Corners[0] = A;
	Triangle.Corners[1] = B;
	Triangle.Corners[2] = C;

	// a new vertex is always wound positively when the predicates are exact; anything else is a bug to report
	if (Orient(Own.Position, Sites[A].Position, Sites[B].Position, Sites[C].Position) <= 0.0)
	{
		++ErrorCount;
	}

	// A flat vertex has no position. Treated as endlessly far, it keeps every later site's test and the search going,
	// rather than stopping early.
	if (GetVertexPosition(Own.Position, Sites[A].Position, Sites[B].Position, Sites[C].Position, Triangle.Center))
	{
		Triangle.ReachSquared = FVector::DistSquared(Triangle.Center, Own.Position);
	}
	else
	{
		Triangle.ReachSquared = TNumericLimits<double>::Max();
	}
}
