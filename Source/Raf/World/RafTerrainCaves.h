#pragma once

#include "CoreMinimal.h"
#include "RafCaveCells.h"
#include "RafCaveGraph.h"
#include "RafCaveSites.h"
#include "RafMegastructurePlan.h"
#include "RafTerrainSettings.h"
#include "Templates/Function.h"
#include <atomic>

/** Which part of the caves a cave distance came from */
enum class ERafCaveTerm : uint8
{
	/** No caves there: outside the band they lie in, with caves off, or where the graph wasn't gathered */
	None,
	/** A tunnel along an edge */
	Tunnel,
	/** A hollow cell */
	Hall,
	/** A megastructure's pocket */
	Megastructure
};

/**
 *  The terrain's caves: tunnels along the edges of 3D Voronoi cells, with one jittered point per cell and no two points
 *  closer than Cave Min Point Spacing allows. A point is inside a tunnel when it's within the tunnel's radius of an
 *  edge, where three cells meet. Some cells are hollow: open caves the size of the cell, under a roof of rock, that the
 *  tunnels along their edges and from their corners lead into. Noise bends the caves, varies the tunnels' width and
 *  roughens the walls with sharp ridges, and the caves reach from just below the ground down without end.
 *
 *  The cell points come from the cave sites layer (FRafCaveSites), which this holds, with the layers built from them:
 *  the sites' exact cells (FRafCaveCells) and the graph of their edges (FRafCaveGraph), which the distance is measured
 *  from. It also holds the megastructure plan (FRafMegastructurePlan), which picks cells for rooms. The sites hollow
 *  each room's cell, so the room floats in a hall, and this carves each room's pocket too, which keeps rock off the
 *  room. A box of lookups gathers what it can need from the graph and the plan once (GatherGraph), and a smaller box
 *  inside it takes its share of that without the layers' caches (FilterGraph).
 *
 *  FRafTerrainField holds one of these and carves it out of the ground. Like the field, it's safe to use from any
 *  thread, and every value depends only on the settings, the seed and the position asked about, whichever box it was
 *  gathered for; the layers only remember what they have worked out.
 */
class FRafTerrainCaves
{
public:

	/** Cave distance where there are no caves */
	static constexpr double FarFromCaves = 1.0e6;

	/**
	 *  The edges near a box and the hollow cells' faces, from the exact cave graph, found once so that the many lookups
	 *  of GetDistance in the box can share them
	 */
	struct FGraphCells
	{
		/** An edge, as a segment in the bent space the caves are looked up in */
		struct FSegment
		{
			FVector Start = FVector::ZeroVector;
			FVector End = FVector::ZeroVector;

			/** A little less than the least distance from any bent point of the box to the segment, so a lookup can stop at the first segment too far to matter */
			double Bound = 0.0;
		};

		/** A site that can be the nearest to a bent point in the box, and where its faces with cells of the other kind (hollow or solid) begin in Faces */
		struct FSite
		{
			FVector Point = FVector::ZeroVector;
			FInt64Vector Cell = FInt64Vector(0, 0, 0);
			bool bHollow = false;
			int32 FirstFace = 0;
			int32 FaceCount = 0;
		};

		/** The edges, not erased, that can come within the reach that counts of a bent point in the box, nearest bound first */
		TArray<FSegment> Edges;

		/** The sites that can be nearest to a bent point in the box */
		TArray<FSite> Sites;

		/** The points of the sites' face neighbours of the other kind, each face being the plane halfway to one */
		TArray<FVector> Faces;

		/** The megastructures' pockets, in the world, that can come nearer a point in the box than the caves can */
		TArray<FRafMegastructurePlan::FPocket> Pockets;

		/** The box they were gathered for */
		FVector Min = FVector::ZeroVector;
		FVector Max = FVector::ZeroVector;

		/** Whether they were gathered; false where there are no caves */
		bool bGathered = false;
	};

	/**
	 *  Bound on Perlin3D's value, for bounding the bend: its largest is about 1.03635 (with the worst gradients, at
	 *  about 0.355, 0.481, 0.5 in a lattice cell), and this leaves room for the search's grid
	 */
	static constexpr double NoiseBound = 1.04;

	/**
	 *  How far beyond the walls GetDistance measures tunnels: past this the tunnel distance depends on the position
	 *  alone, not on which edges are near, so the same point gives the same value in every box
	 */
	static constexpr double TunnelCap = 6400.0;

	/**
	 *  Sets up the caves of InSettings, already corrected by the recipe, from BaseSeed, which the field derives from the
	 *  world seed. GroundHeight gives the ground's height at an X and Y, for the megastructure plan; it's called only
	 *  once regions are built, never here.
	 */
	FRafTerrainCaves(const FRafTerrainSettings& InSettings, uint64 BaseSeed, TFunction<double(double, double)> GroundHeight);

	/**
	 *  Finds the edges and hollow cells' faces that GetDistance can look at for any position from Min to Max, to pass to
	 *  it. A box so big that the search would read more than FRafCaveSites::MaxRangeCells lattice cells is left
	 *  ungathered (bGathered false, logged once), and lookups in it find no caves.
	 */
	void GatherGraph(const FVector& Min, const FVector& Max, FGraphCells& OutGraph) const;

	/**
	 *  Sets OutGraph to the part of Whole, from GatherGraph, that lookups from Min to Max can need, without reading the
	 *  layers. Lookups through it give the same values to the bit as through Whole. The box must lie inside Whole's; one
	 *  that doesn't is gathered on its own instead.
	 */
	void FilterGraph(const FGraphCells& Whole, const FVector& Min, const FVector& Max, FGraphCells& OutGraph) const;

	/**
	 *  Returns how far Position is from the nearest cave wall: negative inside a tunnel or a hollow cell, positive in
	 *  rock, and FarFromCaves outside the band the caves lie in, with caves off, or when Graph wasn't gathered.
	 *  GroundHeight must be the ground's height at Position's X and Y, and Graph must come from GatherGraph or
	 *  FilterGraph for a box that holds Position. It measures to the nearest edge as a capsule, up to TunnelCap beyond
	 *  the walls, and to the nearest site's faces with its true face neighbours of the other kind, with the band,
	 *  width, ridges, roof and mouths on top, and the megastructures' pockets, measured in the world, unbent. Chunks
	 *  sample it on a grid (see FRafTerrainField::CaveGridStep). OutTerm, when given, says which part of the caves the
	 *  distance came from.
	 */
	double GetDistance(const FVector& Position, double GroundHeight, const FGraphCells& Graph, ERafCaveTerm* OutTerm = nullptr) const;

	/** Returns where Position's caves are looked up: Position bent by the meander noise */
	FVector GetBentPosition(const FVector& Position) const;

	/** Returns how far GetBentPosition can move a point along each axis, at most */
	FVector GetBendBound() const;

	/** Returns how far from an edge GetDistance looks for it: TunnelCap plus the widest a tunnel's walls reach */
	double GetEdgeReach() const;

	/** Returns the cave sites layer the cell points come from */
	const FRafCaveSites& GetSites() const { return Sites; }

	/** Returns the megastructure plan layer: which cells hold rooms */
	const FRafMegastructurePlan& GetMegastructures() const { return Megastructures; }

	/** Returns the cave cells layer, the sites' exact Voronoi cells */
	const FRafCaveCells& GetCells() const { return CaveCells; }

	/** Returns the cave graph layer, the cells' edges */
	const FRafCaveGraph& GetGraph() const { return CaveGraph; }

private:

	/** Returns how far the tunnels have narrowed where they near Cave Min Depth, from 1 to 0, at Depth below the ground */
	double GetBand(double Depth) const;

	/**
	 *  Returns the cave distance from the distance to the nearest edge, which GetDistance caps at GetEdgeReach, and to
	 *  the nearest face between a hollow cell and a solid one, FarFromCaves or -FarFromCaves where there's none, at
	 *  Position, its bent point Bent, Depth below the ground and Band: the tunnels' width and ridges, the halls' roof,
	 *  and the mouths between them. Sets OutTerm, when given, to which part it came from.
	 */
	double Compose(const FVector& Position, const FVector& Bent, double Depth, double Band, double EdgeDistance, double HollowDistance, ERafCaveTerm* OutTerm) const;

	/**
	 *  Sets each of Edges' bounds from the bent box around Center that reaches HalfDiagonal from it, and sorts them by
	 *  bound, nearest first. Only the order changes which edges a lookup weighs, never the distance it finds.
	 */
	static void SortByBound(TArray<FGraphCells::FSegment>& Edges, const FVector& Center, double HalfDiagonal);

	/**
	 *  Returns Graph's site nearest Point, the lowest ID winning a tie, or null when it has none. Graph holds the
	 *  nearest site of every bent point of its box, so for such a point this is the nearest of all.
	 */
	static const FGraphCells::FSite* FindNearestSite(const FGraphCells& Graph, const FVector& Point);

	/** Logs, the first time only, that GatherGraph left the box from Min to Max ungathered, and why */
	void ReportRefusedGather(const FString& Reason, const FVector& Min, const FVector& Max) const;

	/** The terrain settings, after the recipe's corrections */
	FRafTerrainSettings Settings;

	/** The cell points: one per lattice cell, kept or given way, and hollow or not, a room's cell included */
	FRafCaveSites Sites;

	/** The megastructure plan, which reads Sites' raw stages and the bend, so declared after Sites, and which Sites' last stage reads */
	FRafMegastructurePlan Megastructures;

	/** The sites' exact cells, built from Sites, so declared after it */
	FRafCaveCells CaveCells;

	/** The cells' edges, built from CaveCells */
	FRafCaveGraph CaveGraph;

	/** Seeds of the caves' noise layers, derived from the field's base seed */
	uint64 CaveBendSeed = 0;
	uint64 CaveWidthSeed = 0;
	uint64 CaveRidgeSeed = 0;

	/** Whether GatherGraph has logged a box it left ungathered, and FilterGraph a box outside its whole, which each do once */
	mutable std::atomic<bool> bReportedRefusedGather{ false };
	mutable std::atomic<bool> bReportedOutsideFilter{ false };
};
