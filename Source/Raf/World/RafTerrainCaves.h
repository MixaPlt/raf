#pragma once

#include "CoreMinimal.h"
#include "RafCaveSites.h"
#include "RafTerrainSettings.h"

/**
 *  The terrain's caves: tunnels along the edges of 3D Voronoi cells, with one jittered point per cell and no two points
 *  closer than Cave Min Point Spacing allows. A point is inside a tunnel when it's within the tunnel's radius of an
 *  edge, where three cells meet. Some cells are hollow: open caves the size of the cell, under a roof of rock, that the
 *  tunnels along their edges and from their corners lead into. Noise bends the caves, varies the tunnels' width and
 *  roughens the walls with sharp ridges, and the caves reach from just below the ground down without end.
 *
 *  The cell points come from the cave sites layer (FRafCaveSites), which this holds. FRafTerrainField holds one of these
 *  and carves it out of the ground. Like the field, it's safe to use from any thread, and every value depends only on
 *  the settings, the seed and the position asked about; the sites layer only remembers what it has worked out.
 */
class FRafTerrainCaves
{
public:

	/** Cave distance where there are no caves */
	static constexpr double FarFromCaves = 1.0e6;

	/** The points of a box of Voronoi cells, found once so that the many cave lookups of a chunk can share them */
	struct FCells
	{
		/** One cell: its point, unless the point gave way to a neighbour's (see Cave Min Point Spacing), and whether it's hollow */
		using FCell = FRafCaveSites::FSite;

		int64 FirstX = 0;
		int64 FirstY = 0;
		int64 FirstZ = 0;
		int32 CountX = 0;
		int32 CountY = 0;
		int32 CountZ = 0;
		TArray<FCell> Cells;
	};

	/** Sets up the caves of InSettings, already corrected by the recipe, from BaseSeed, which the field derives from the world seed */
	FRafTerrainCaves(const FRafTerrainSettings& InSettings, uint64 BaseSeed);

	/** Finds the cells that GetDistance can look at for any position from Min to Max, to pass to it */
	void GatherCells(const FVector& Min, const FVector& Max, FCells& OutCells) const;

	/**
	 *  Returns how far Position is from the nearest cave wall: negative inside a tunnel or a hollow cell, positive in
	 *  rock, and FarFromCaves where there are no caves. GroundHeight must be the ground's height at Position's X and Y.
	 *  Exact but slow, so chunks sample it on a grid (see FRafTerrainField::CaveGridStep). Cells, from GatherCells for a
	 *  box around Position, saves finding the cell points again; the result is the same with or without it.
	 */
	double GetDistance(const FVector& Position, double GroundHeight, const FCells* Cells = nullptr) const;

	/** Returns the cave sites layer the cell points come from */
	const FRafCaveSites& GetSites() const { return Sites; }

private:

	/**
	 *  Sets OutPoint to the point of cell CellX, CellY, CellZ and bOutHollow to whether the cell is hollow, from Cells when
	 *  they hold it, and returns whether the cell has a point
	 */
	bool GetCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FCells* Cells, FVector& OutPoint, bool& bOutHollow) const;

	/** The terrain settings, after the recipe's corrections */
	FRafTerrainSettings Settings;

	/** The cell points: one per lattice cell, kept or given way, and hollow or not */
	FRafCaveSites Sites;

	/** Seeds of the caves' noise layers, derived from the field's base seed */
	uint64 CaveBendSeed = 0;
	uint64 CaveWidthSeed = 0;
	uint64 CaveRidgeSeed = 0;

	/** Layers of cells searched above and below a point's own for its nearest cell points */
	int32 CaveVerticalReach = 1;
};
