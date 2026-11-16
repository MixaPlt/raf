#pragma once

#include "CoreMinimal.h"
#include "RafTerrainSettings.h"
#include "RafWorldLayer.h"

/**
 *  The cave sites layer: the points the caves' Voronoi cells grow from, one candidate per lattice cell (Cave Cell Size
 *  wide and Cave Cell Height tall), built in tiles of TileCells cells along each side. Each tile runs these stages, in
 *  order:
 *  - Lattice places each cell's candidate point at random inside the cell, from a hash of the cell.
 *  - Spacing marks the points that give way to a neighbour's (Cave Min Point Spacing). It reads the neighbours' raw
 *    candidates, never which of them were kept, so a cell decides from its neighbours alone, and a tile needs nothing
 *    from the tiles around it.
 *  - Hollow tags the cells that keep their point and are hollow (Cave Hollow Cell Chance).
 *  A point that gives way stays in its tile, marked, so later layers and debug views still see it.
 *
 *  FRafTerrainCaves holds one and carves the tunnels and halls from the points that are kept. Safe to use from any
 *  thread: a site depends only on the settings, the seed and its cell.
 */
class FRafCaveSites final : public IRafWorldLayer
{
public:

	/** How far a cell's point may sit from the cell's center, as a share of the cell. Below 1, so the 3×3 search around a point still finds its nearest points. */
	static constexpr double CellJitter = 0.9;

	/** Cells along each side of a tile */
	static constexpr int32 TileCells = 4;

	/**
	 *  Most tiles kept before the cache is emptied: about 36 MB at about 2.2 KB a tile. A player's surroundings take a
	 *  dozen or so tiles with BP_WorldGenerator's 576 m cells, and about 100 with the C++ default 96 m cells.
	 */
	static constexpr int32 MaxTiles = 16384;

	/** One lattice cell's site */
	struct FSite
	{
		/** Where the cell's candidate point lies, whether or not the cell keeps it */
		FVector Point = FVector::ZeroVector;

		/** Whether the cell keeps its point; false when it gave way to a neighbour's (Spacing) */
		bool bHasPoint = false;

		/** Whether the cell is hollow, which only a cell that keeps its point can be (Hollow) */
		bool bHollow = false;
	};

	/** The sites of TileCells cubed cells, X fastest, then Y, then Z */
	struct FTile
	{
		/** The tile's coordinates: its first cell's divided by TileCells */
		FInt64Vector Key = FInt64Vector(0, 0, 0);

		/** The sites, TileCells cubed, X fastest, then Y, then Z */
		TArray<FSite> Sites;

		/** Hash of every site, for checking that the tile comes out the same each time it's built */
		uint32 Hash = 0;
	};

	/** Sets up the sites of InSettings, already corrected by the recipe, from BaseSeed, which the field derives from the world seed */
	FRafCaveSites(const FRafTerrainSettings& InSettings, uint64 BaseSeed);

	/**
	 *  Sets OutSites to the sites of the box of cells starting at First, Count cells along each axis, X fastest, then Y,
	 *  then Z, from the cached tiles, building the missing ones
	 */
	void GetSites(const FInt64Vector& First, const FIntVector& Count, TArray<FSite>& OutSites) const;

	/**
	 *  Works the site of the lattice cell at Cell out from scratch, through the same stages a tile's sites go through,
	 *  without the cache. For single scattered lookups, where taking the cache's lock would cost more than the work.
	 */
	FSite BuildSite(const FInt64Vector& Cell) const;

	//~ Begin IRafWorldLayer
	virtual const TCHAR* GetName() const override { return TEXT("Cave sites"); }
	virtual FRafLayerStats GetStats() const override;
	virtual int32 Verify(TArray<FString>& OutMismatches) const override;
	//~ End IRafWorldLayer

private:

	/** Returns the tile at Key, building it first if no thread has */
	TSharedRef<const FTile> GetTile(const FInt64Vector& Key) const;

	/** Builds the tile at Key from scratch, each site through BuildSite's stages */
	TSharedRef<const FTile> BuildTile(const FInt64Vector& Key) const;

	/** Returns where the jittered candidate point of cell CellX, CellY, CellZ lies (Lattice) */
	FVector GetCandidatePoint(int64 CellX, int64 CellY, int64 CellZ) const;

	/**
	 *  Returns whether cell CellX, CellY, CellZ keeps its point Candidate: false when a neighbour's point is closer than
	 *  the minimum spacing and has a higher priority. Neighbours that give way still count, so the points that are
	 *  kept are never too close, and each cell decides from its neighbours alone (Spacing).
	 */
	bool KeepsCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FVector& Candidate) const;

	/** Returns whether cell CellX, CellY, CellZ is hollow, from Cave Hollow Cell Chance. Only matters for a cell that keeps its point (Hollow). */
	bool IsHollowCell(int64 CellX, int64 CellY, int64 CellZ) const;

	/** Returns the hash of every site in Tile, field by field */
	static uint32 HashTile(const FTile& Tile);

	/** Width and height of the lattice cells, from Cave Cell Size and Cave Cell Height */
	double CellSize = 0.0;
	double CellHeight = 0.0;

	/** Cave Hollow Cell Chance */
	double HollowCellChance = 0.0;

	/** Closest two cell points may come, in centimeters, from Cave Min Point Spacing */
	double MinPointDistance = 0.0;

	/** Seeds of the candidate points, their priorities and the hollow cells, derived from the field's base seed */
	uint64 CaveSeed = 0;
	uint64 CavePrioritySeed = 0;
	uint64 CaveHollowSeed = 0;

	/** The tiles built so far */
	TRafLayerCache<FInt64Vector, FTile> Tiles;
};
