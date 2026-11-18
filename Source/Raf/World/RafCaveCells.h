#pragma once

#include "CoreMinimal.h"
#include "RafVoronoiCell.h"
#include "RafWorldLayer.h"

class FRafCaveSites;

/**
 *  The cave cells layer: each cave site's exact Voronoi cell, keyed by the site's lattice cell. It has one stage:
 *  - Clip cuts a box around the site with the kept sites around it, nearest first (FRafVoronoiCell), and widens the
 *    window of sites it reads until no site outside it can reach the cell: once it holds every site within twice the
 *    distance to the cell's farthest vertex.
 *  Exact predicates decide which sites meet at each vertex, and one formula in ID order places it, so every cell that
 *  shares a vertex agrees on it to the bit, whichever cell or machine works it out (CheckAgreement checks that).
 *
 *  The cells are of the Voronoi diagram restricted to Max Reach: a cell's search stops at sites twice that far, so a
 *  cell that would reach farther, which the lattice's sites never allow, is cut off there and marked Truncated. Its
 *  vertices up to Max Reach are still exact.
 *
 *  FRafTerrainCaves holds one, after the sites. Safe to use from any thread.
 */
class FRafCaveCells final : public IRafWorldLayer
{
public:

	/** Memory the kept cells may take before the cache is emptied, at about 2 KB a cell */
	static constexpr int64 MaxBytes = 32 * 1024 * 1024;

	/** A site that shares a face with the cell */
	struct FNeighbour
	{
		/** The neighbour's lattice cell, its ID */
		FInt64Vector Site = FInt64Vector(0, 0, 0);

		/** Where its point lies */
		FVector Point = FVector::ZeroVector;

		/** Whether its cell is hollow */
		bool bHollow = false;
	};

	/** A vertex of the cell: the three neighbours meeting the cell's site there, and where (see FRafVoronoiCell::FVertex) */
	using FVertex = FRafVoronoiCell::FVertex;

	/** One site's cell */
	struct FCell
	{
		/** The site's lattice cell, the key */
		FInt64Vector Site = FInt64Vector(0, 0, 0);

		/** Where the site's point lies */
		FVector Point = FVector::ZeroVector;

		/** Whether the site keeps its point. One that gave way has no cell, and the rest is empty. */
		bool bHasPoint = false;

		/** Whether the site's cell is hollow */
		bool bHollow = false;

		/** Whether the cell reaches past Max Reach and was cut off there */
		bool bTruncated = false;

		/** The sites sharing a face with the cell, sorted by ID */
		TArray<FNeighbour> Neighbours;

		/** The cell's vertices, sorted by their neighbours */
		TArray<FVertex> Vertices;

		/** Distance from the site's point to the farthest vertex */
		double Reach = 0.0;

		/** Sites the search read, for the stats */
		int32 SitesRead = 0;

		/** Vertices that came out flat or inside out, and sites that cut every vertex, which exact predicates rule out: nonzero means a bug */
		int32 ErrorCount = 0;

		/** Hash of everything above, for checking that the cell comes out the same each time it's built */
		uint32 Hash = 0;

		/** Returns the memory the cell takes, for the cache's limit */
		int64 GetAllocatedBytes() const { return sizeof(FCell) + Neighbours.GetAllocatedSize() + Vertices.GetAllocatedSize(); }

		/** Returns the index in Neighbours of the site with ID Id, or INDEX_NONE */
		int32 FindNeighbour(const FInt64Vector& Id) const;
	};

	/** Sets up the cells of the sites InSites gives, which must outlive it */
	explicit FRafCaveCells(const FRafCaveSites& InSites);

	/** Returns the cell of the site in lattice cell Site, building it first if no thread has */
	TSharedRef<const FCell> GetCell(const FInt64Vector& Site) const;

	/** Returns the cell of the site in lattice cell Site if it's kept, without building it */
	TSharedPtr<const FCell> FindCell(const FInt64Vector& Site) const { return Cells.Find(Site); }

	/** Returns how far from its site a cell can reach before it's truncated */
	double GetMaxReach() const { return MaxReach; }

	//~ Begin IRafWorldLayer
	virtual const TCHAR* GetName() const override { return TEXT("Cave cells"); }
	virtual FRafLayerStats GetStats() const override { return Cells.GetStats(); }
	virtual int32 Verify(TArray<FString>& OutMismatches) const override;
	virtual void CheckAgreement(TArray<FString>& OutProblems) const override;
	virtual FString GetDetails() const override;
	//~ End IRafWorldLayer

private:

	/** Builds the cell of the site in lattice cell Site from scratch */
	TSharedRef<const FCell> BuildCell(const FInt64Vector& Site) const;

	/** Clips Cell, which holds its site already, from the sites around it (Clip) */
	void Clip(FCell& Cell) const;

	/** Returns the hash of Cell, field by field */
	static uint32 HashCell(const FCell& Cell);

	/** Returns whether A and B hold the same cell, to the bit */
	static bool IsSame(const FCell& A, const FCell& B);

	/** The sites the cells grow from */
	const FRafCaveSites& Sites;

	/** Width and height of the sites' lattice cells */
	double CellSize = 0.0;
	double CellHeight = 0.0;

	/** How far from its site a cell can reach before it's truncated: twice a lattice cell's diagonal */
	double MaxReach = 0.0;

	/** The cells built so far */
	TRafLayerCache<FInt64Vector, FCell> Cells;

	/** Whether a cell with clipper errors, or a truncated one, has been logged, which happens once each */
	mutable std::atomic<bool> bReportedError{ false };
	mutable std::atomic<bool> bReportedTruncated{ false };
};
