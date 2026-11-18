#pragma once

#include "CoreMinimal.h"

/**
 *  One site's Voronoi cell, worked out exactly by cutting it with one site after another (a dual-form cell clipper).
 *  The cell is kept as a closed surface of triangles: each triangle is three neighbouring sites, and stands for one of
 *  the cell's vertices, the point as near the own site as those three. Whether a new site cuts a vertex off is decided
 *  by exact predicates on the sites' stored positions (UE::Geometry::ExactPredicates), and exact ties by the sites'
 *  IDs (a symbolic perturbation), so the topology is exact: it doesn't depend on the order the sites come in, and every
 *  cell that shares a vertex agrees on it, on every machine. Positions come from one formula in ID order
 *  (GetVertexPosition), so every cell that has a vertex gets the same bits for it.
 *
 *  It starts as a box bounded by six virtual sites, which real sites then cut away. It knows nothing about caves:
 *  FRafCaveCells feeds it the cave sites. One per thread; it isn't safe to share.
 */
class FRafVoronoiCell
{
public:

	/** A site: where it is and its ID, which orders the sites for breaking ties and for sorting results */
	struct FSite
	{
		FVector Position = FVector::ZeroVector;
		FInt64Vector Id = FInt64Vector(0, 0, 0);

		/** Whether it's one of the six sites that bound the cell before real sites do. They come after every real site. */
		bool bVirtual = false;

		/** Bits the caller attaches to the site, which results carry along */
		uint8 Flags = 0;
	};

	/** A vertex of the cell, as the three neighbours that meet the own site there */
	struct FTriangle
	{
		/** Indices into GetSites(), wound so that Orient3D(own site, first, second, third) is positive */
		int32 Corners[3] = { 0, 0, 0 };

		/** Where the vertex lies, roughly: from the four sites in the order they came, so only for the reach */
		FVector Center = FVector::ZeroVector;

		/** Squared distance from the own site to Center */
		double ReachSquared = 0.0;
	};

	/** A vertex in canonical form, for results that must be the same whichever cell or order they come from */
	struct FVertex
	{
		/** The three neighbours, as indices into the sorted neighbours, the lowest first, wound as the triangle is */
		int32 Neighbours[3] = { 0, 0, 0 };

		/** Where the four cells meet, from GetVertexPosition with the four sites in ID order */
		FVector Position = FVector::ZeroVector;
	};

	/** Starts the cell of Own: a box whose faces lie Bound / 2 from it, cut by six virtual sites Bound away along the axes */
	void Reset(const FSite& InOwn, double Bound);

	/** Cuts the cell by the half of space nearer Site, if that reaches it. Returns whether it did, and Site became a neighbour. */
	bool Clip(const FSite& Site);

	/** Returns how far the cell's farthest vertex lies from the own site, roughly. No site twice as far can cut the cell. */
	double GetReach() const { return FMath::Sqrt(MaxReachSquared); }

	/** Returns whether a virtual site still bounds the cell */
	bool HasVirtualNeighbour() const;

	/**
	 *  Returns how many vertices came out flat or inside out, and how many sites cut every vertex (which Clip turns
	 *  away), since Reset. Exact predicates rule out both: nonzero means a bug.
	 */
	int32 GetErrorCount() const { return ErrorCount; }

	/** Returns how many sphere tests came out exactly tied and were broken by ID, since Reset */
	int32 GetTieCount() const { return TieCount; }

	/** Returns the site the cell belongs to */
	const FSite& GetOwn() const { return Own; }

	/** Returns the sites that have cut the cell, virtual ones first; some may have been cut away by later sites since */
	const TArray<FSite>& GetSites() const { return Sites; }

	/** Returns the cell's vertices */
	const TArray<FTriangle>& GetTriangles() const { return Triangles; }

	/**
	 *  Writes the cell in canonical form: OutNeighbours, its real neighbours sorted by ID, and OutVertices, its vertices
	 *  whose sites are all real, sorted by their neighbours. Returns how many vertices it left out for having a virtual
	 *  site, which happens only while one still bounds the cell.
	 */
	int32 GetCanonical(TArray<FSite>& OutNeighbours, TArray<FVertex>& OutVertices) const;

	/** Returns whether A comes before B: real sites by ID (IsIdLess), and then virtual ones */
	static bool IsBefore(const FSite& A, const FSite& B);

	/** Returns whether ID A comes before ID B: by X, then Y, then Z. Every result sorted by site is sorted this way. */
	static bool IsIdLess(const FInt64Vector& A, const FInt64Vector& B);

	/**
	 *  Returns the point equally far from A, B, C and D. Pass them in ID order (IsBefore) so every cell that has the
	 *  vertex gets the same bits. Returns false, leaving OutPosition at A, when the four lie in one plane.
	 */
	static bool GetVertexPosition(const FVector& A, const FVector& B, const FVector& C, const FVector& D, FVector& OutPosition);

private:

	/** Returns whether Site lies inside the sphere through the own site and Triangle's three, with exact ties broken by ID */
	bool IsInConflict(const FTriangle& Triangle, const FSite& Site) const;

	/** Adds the vertex where the own site meets Sites A, B and C, which must already be wound positively */
	void AddTriangle(int32 A, int32 B, int32 C);

	/** The site the cell belongs to */
	FSite Own;

	/** The sites that have cut the cell, the six virtual ones first */
	TArray<FSite> Sites;

	/** The cell's vertices */
	TArray<FTriangle> Triangles;

	/** Largest ReachSquared of the vertices */
	double MaxReachSquared = 0.0;

	/** Vertices that came out flat or inside out, and sites that cut every vertex */
	int32 ErrorCount = 0;

	/** Sphere tests that came out exactly tied, counted by the tests themselves */
	mutable int32 TieCount = 0;

	/** Scratch for Clip: the vertices a site cuts off, and the edges around them as pairs of sites */
	TArray<int32> Conflicts;
	TArray<TPair<int32, int32>> Rim;
};
