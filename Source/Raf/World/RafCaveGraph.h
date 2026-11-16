#pragma once

#include "CoreMinimal.h"
#include "RafWorldLayer.h"

class FRafCaveCells;

/**
 *  The cave graph layer: the edges of the cave sites' Voronoi diagram, where three cells meet and the tunnels run, as
 *  data. A piece is one site's node, keyed by its lattice cell, and holds the edges that site owns: those whose three
 *  sites it's the lowest of (FRafVoronoiCell::IsIdLess), so every edge has exactly one owner. Its stages, in order:
 *  - Edges reads the site's cell (FRafCaveCells) and gives each owned edge its three sites and its two ends: the
 *    junctions where a fourth cell meets it, each named by that fourth site.
 *  - Tags marks how many of the edge's three cells are hollow: none for a tunnel through rock, one or two for an edge
 *    along a hall's walls, three for one inside a hall.
 *  An end past Max Reach (see FRafCaveCells) is cut there, and an edge whose both ends are is left out, which the
 *  lattice's sites never call for. Later phases add stages that read neighbouring cells: erasing edges and tapering
 *  dead ends.
 *
 *  The edges lie in the space the caves are looked up in, which noise bends (see FRafTerrainCaves): the tunnel along
 *  an edge lies up to Cave Meander of a cell away from it. FRafTerrainCaves holds one, after the cells. Safe to use
 *  from any thread.
 */
class FRafCaveGraph final : public IRafWorldLayer
{
public:

	/** Memory the kept nodes may take before the cache is emptied, at about 2 KB a node */
	static constexpr int64 MaxBytes = 32 * 1024 * 1024;

	/** An edge of the graph */
	struct FEdge
	{
		/** The three sites the edge lies between, by lattice cell: the owner, then the other two by ID */
		FInt64Vector Sites[3];

		/** Where the edge ends: at a junction first, by its fourth site's ID, and a cut end after one */
		FVector Ends[2];

		/** The fourth site of each end's junction, or the owner's own ID for a cut end */
		FInt64Vector EndSites[2];

		/** Which ends are cut at Max Reach rather than at a junction: bit 0 for the first, bit 1 for the second */
		uint8 CutEnds = 0;

		/** How many of the three sites are hollow (Tags) */
		uint8 HollowCount = 0;
	};

	/** One site's node */
	struct FNode
	{
		/** The site's lattice cell, the key */
		FInt64Vector Site = FInt64Vector(0, 0, 0);

		/** Where the site's point lies */
		FVector Point = FVector::ZeroVector;

		/** Whether the site keeps its point; one that gave way owns no edges */
		bool bHasPoint = false;

		/** Whether the site's cell is hollow */
		bool bHollow = false;

		/** The edges the site owns, sorted by their second and third sites */
		TArray<FEdge> Edges;

		/** Hash of everything above, for checking that the node comes out the same each time it's built */
		uint32 Hash = 0;

		/** Returns the memory the node takes, for the cache's limit */
		int64 GetAllocatedBytes() const { return sizeof(FNode) + Edges.GetAllocatedSize(); }
	};

	/** Sets up the graph of the cells InCells gives, which must outlive it */
	explicit FRafCaveGraph(const FRafCaveCells& InCells);

	/** Returns the node of the site in lattice cell Site, building it first if no thread has */
	TSharedRef<const FNode> GetNode(const FInt64Vector& Site) const;

	//~ Begin IRafWorldLayer
	virtual const TCHAR* GetName() const override { return TEXT("Cave graph"); }
	virtual FRafLayerStats GetStats() const override { return Nodes.GetStats(); }
	virtual int32 Verify(TArray<FString>& OutMismatches) const override;
	virtual FString GetDetails() const override;
	//~ End IRafWorldLayer

private:

	/** Builds the node of the site in lattice cell Site from scratch */
	TSharedRef<const FNode> BuildNode(const FInt64Vector& Site) const;

	/** Returns the hash of Node, field by field */
	static uint32 HashNode(const FNode& Node);

	/** Returns whether A and B hold the same node, to the bit */
	static bool IsSame(const FNode& A, const FNode& B);

	/** The cells the edges come from */
	const FRafCaveCells& Cells;

	/** The nodes built so far */
	TRafLayerCache<FInt64Vector, FNode> Nodes;
};
