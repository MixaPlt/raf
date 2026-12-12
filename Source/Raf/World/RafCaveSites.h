#pragma once

#include "CoreMinimal.h"
#include "RafTerrainSettings.h"
#include "RafWorldLayer.h"

class FRafMegastructurePlan;

/**
 *  The cave sites layer: the points the caves' Voronoi cells grow from, one candidate per lattice cell (Cave Cell Size
 *  wide and Cave Cell Height tall), built in tiles of TileCells cells along each side. Each tile runs these stages, in
 *  order:
 *  - Lattice places each cell's candidate point at random inside the cell, from a hash of the cell.
 *  - Spacing marks the points that give way to a neighbour's (Cave Min Point Spacing). It reads the neighbours' raw
 *    candidates, never which of them were kept, so a cell decides from its neighbours alone, and a tile needs nothing
 *    from the tiles around it.
 *  - Hollow tags the cells that keep their point and are hollow (Cave Hollow Cell Chance).
 *  - Megastructure halls hollows the cell of each room in the megastructure plan (FRafMegastructurePlan), so the room
 *    floats at its cell's point in an open hall that the tunnels lead into (the user's call, 2026-11-18). It's the only
 *    stage that reads another layer, and the plan reads only the stages before it (BuildRawSite), so neither layer
 *    waits on the other.
 *  A point that gives way stays in its tile, marked, so later layers and debug views still see it.
 *
 *  FRafTerrainCaves holds one and carves the tunnels and halls from the points that are kept. Safe to use from any
 *  thread: a site depends only on the settings, the seed and its cell, and on the plan, which depends on nothing else.
 */
class FRafCaveSites final : public IRafWorldLayer
{
public:

	/**
	 *  How far a cell's point may sit from the cell's center, as a share of the cell. Below 1, so a cell's point stays
	 *  inside its own cell, which GetCellRange, Spacing's search of the 26 neighbours and the cave cells' Max Reach rely on.
	 */
	static constexpr double CellJitter = 0.9;

	/** Cells along each side of a tile */
	static constexpr int32 TileCells = 4;

	/**
	 *  Memory the kept tiles may take before the cache is emptied, at about 2.2 KB a tile. A player's surroundings take a
	 *  dozen or so tiles with BP_WorldGenerator's 576 m cells, and about 100 with the C++ default 96 m cells, and the
	 *  cave cells layer reads a few km around them.
	 */
	static constexpr int64 MaxBytes = 32 * 1024 * 1024;

	/** One lattice cell's site */
	struct FSite
	{
		/** Where the cell's candidate point lies, whether or not the cell keeps it */
		FVector Point = FVector::ZeroVector;

		/** Whether the cell keeps its point; false when it gave way to a neighbour's (Spacing) */
		bool bHasPoint = false;

		/** Whether the cell is hollow, which only a cell that keeps its point can be (Hollow, Megastructure halls) */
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

		/** Returns the memory the tile takes, for the cache's limit */
		int64 GetAllocatedBytes() const { return sizeof(FTile) + Sites.GetAllocatedSize(); }
	};

	/** A site and the lattice cell it belongs to, its ID */
	struct FCellSite
	{
		FInt64Vector Cell = FInt64Vector(0, 0, 0);
		FSite Site;
	};

	/** Sets up the sites of InSettings, already corrected by the recipe, from BaseSeed, which the field derives from the world seed */
	FRafCaveSites(const FRafTerrainSettings& InSettings, uint64 BaseSeed);

	/**
	 *  Gives the Megastructure halls stage the plan it reads, which must outlive this layer. The plan reads this layer's
	 *  raw stages, so it's made after this layer, and this must be called before any site is built. Without a plan, no
	 *  cell is hollowed for a room.
	 */
	void SetMegastructures(const FRafMegastructurePlan& InMegastructures) { Megastructures = &InMegastructures; }

	/** Returns the width of the lattice cells, Cave Cell Size */
	double GetCellSize() const { return CellSize; }

	/** Returns the height of the lattice cells, Cave Cell Height */
	double GetCellHeight() const { return CellHeight; }

	/**
	 *  Sets OutFirst and OutLast to the first and last lattice cells, along each axis, that can hold a point within Radius
	 *  of Center. A cell's point lies inside the cell, so no cell outside them can.
	 */
	void GetCellRange(const FVector& Center, double Radius, FInt64Vector& OutFirst, FInt64Vector& OutLast) const;

	/**
	 *  Sets OutSites to the sites, kept or not, whose points lie within Radius of Center, Z slowest, then Y, then X.
	 *  Returns false, leaving it empty, for a radius that takes in more than MaxRangeCells lattice cells.
	 */
	bool GetSitesWithin(const FVector& Center, double Radius, TArray<FCellSite>& OutSites) const;

	/**
	 *  Finds the kept site nearest Point, the lowest ID (FRafVoronoiCell::IsIdLess) winning a tie, no farther than
	 *  MaxDistance. Returns whether there is one; false too when the search would read more than MaxRangeCells cells.
	 */
	bool FindNearest(const FVector& Point, double MaxDistance, FCellSite& OutSite) const;

	/** Most lattice cells GetSitesWithin reads at once */
	static constexpr int64 MaxRangeCells = 1 << 20;

	/**
	 *  Sets OutSites to the sites of the box of cells starting at First, Count cells along each axis, X fastest, then Y,
	 *  then Z, from the cached tiles, building the missing ones
	 */
	void GetSites(const FInt64Vector& First, const FIntVector& Count, TArray<FSite>& OutSites) const;

	/**
	 *  Works the site of the lattice cell at Cell out from scratch, through the same stages a tile's sites go through,
	 *  without this layer's cache (Megastructure halls reads the plan's). For single scattered lookups, where taking
	 *  this layer's cache's lock would cost more than the work.
	 */
	FSite BuildSite(const FInt64Vector& Cell) const;

	/**
	 *  Works the site of the lattice cell at Cell out through the stages that come before Megastructure halls, the one
	 *  that reads another layer: Lattice, Spacing and Hollow, which are pure functions of the cell, the settings and the
	 *  seed. The megastructure plan reads these, so that Megastructure halls can read the plan.
	 */
	FSite BuildRawSite(const FInt64Vector& Cell) const;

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

	/** The megastructure plan, whose rooms' cells Megastructure halls hollows; null until SetMegastructures */
	const FRafMegastructurePlan* Megastructures = nullptr;

	/** The tiles built so far */
	TRafLayerCache<FInt64Vector, FTile> Tiles;
};
