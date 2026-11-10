#pragma once

#include "CoreMinimal.h"
#include "RafTerrainField.generated.h"

/**
 *  Tunables for the generated terrain: hills and mountains for the ground, and the caves carved through it.
 *  ARafWorldGenerator holds one. Every machine builds the terrain from these settings and the replicated seed,
 *  so they must be the same on every machine: set them in the generator's Blueprint or in the level, never
 *  per machine or during play.
 */
USTRUCT(BlueprintType)
struct FRafTerrainSettings
{
	GENERATED_BODY()

	/** Height of the ground before hills and mountains are added */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm"))
	float BaseHeight = 0.0f;

	/** How far the hills rise above and dip below the base height, at most. Most hills stay within about half of it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="0"))
	float HillHeight = 6000.0f;

	/** Width of the largest hills. Each further layer adds hills half as wide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float HillSize = 40000.0f;

	/** Number of hill layers. More layers add finer bumps and cost more to generate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="1", ClampMax="10"))
	int32 HillLayers = 5;

	/** Height of each hill layer relative to the one before. Higher values make rougher ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="0", ClampMax="1"))
	float HillRoughness = 0.45f;

	/** Height of the tallest mountain ridges above the hills */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="0"))
	float MountainHeight = 15000.0f;

	/** Width of a mountain range's largest ridges */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float MountainSize = 60000.0f;

	/** Width of the patches of mountains and of the plains between them */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float MountainRegionSize = 250000.0f;

	/** Roughly how much of the land has mountains, from 0 (none) to 1 (everywhere) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="0", ClampMax="1"))
	float MountainCoverage = 0.35f;

	/**
	 *  Carves caves through the ground: tunnels along the edges of 3D Voronoi cells, where three cells meet, and some
	 *  cells hollowed out whole. The tunnels form a lattice with four meeting at each junction, from Cave Min Depth below
	 *  the ground down without end.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves")
	bool bCaves = true;

	/** Width of the Voronoi cells. The tunnels run along the cells' edges, so this sets how far apart they are. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="2000"))
	float CaveCellSize = 9600.0f;

	/** Height of the Voronoi cells. Cells flatter than they're wide make more of the tunnels level, joined by shorter shafts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="1000"))
	float CaveCellHeight = 4800.0f;

	/**
	 *  Closest two cell points may come, as a share of a cell's smaller side (Cave Cell Height for flat cells). Where two
	 *  would be closer, one of them gives way and its neighbours share out its cell, so no cell is thin enough to crowd
	 *  tunnels together and make them meet at sharp angles. At 0 every cell keeps its point, and neighbouring points can
	 *  come within a tenth of a cell of each other.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="1"))
	float CaveMinPointSpacing = 0.7f;

	/**
	 *  Chance that a Voronoi cell is hollow: the rock between its tunnels is gone, leaving one open cave the size of the
	 *  cell. A tunnel leads away from each of its corners, and hollow neighbours merge into bigger halls. 0 makes none.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="1"))
	float CaveHollowCellChance = 0.12f;

	/** Least rock between a hollow cell and the ground above it, so hollow cells never break through the ground. It's never less than Cave Min Depth. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveHollowCellRoof = 5000.0f;

	/** Rounds the mouths where tunnels open into hollow cells, as a share of the tunnel's radius. 0 leaves sharp edges. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="2"))
	float CaveHollowMouthRounding = 1.0f;

	/** Depth below the ground where the caves begin. At 0 tunnels open onto the ground; deeper, they narrow to an end beneath it. They have no lower end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveMinDepth = 0.0f;

	/** Distance over which tunnels narrow to an end where they reach Cave Min Depth */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveEndLength = 1500.0f;

	/** Radius of the narrowest stretches of tunnel */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="50"))
	float CaveMinRadius = 500.0f;

	/** Radius of the widest stretches of tunnel */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="50"))
	float CaveMaxRadius = 1200.0f;

	/** How far noise bends the tunnels away from straight lines, as a share of Cave Cell Size */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="0.5"))
	float CaveMeander = 0.15f;

	/** Distance over which the tunnels bend and change width. Smaller values make twistier tunnels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="500"))
	float CaveTurnDistance = 5000.0f;

	/**
	 *  How far sharp ridges stand out from the cave walls at most, and the cracks between them sink in, as a share of
	 *  the tunnel's radius. A second layer of ridges half as wide adds smaller crags. 0 gives smooth walls.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="1"))
	float CaveWallRoughness = 0.3f;

	/** Width of the largest ridges on the cave walls. Keep it a few times the world generator's Cell Size, or the ridges are too fine for the mesh to show. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="500"))
	float CaveWallRidgeSize = 2400.0f;

	/** Rounds the edges where tunnels open onto the ground */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveEdgeRounding = 200.0f;
};

/**
 *  The terrain's shape as a density field: positive inside rock, negative in air, zero on the surface. The ground
 *  height comes from layered noise. Caves follow the edges of 3D Voronoi cells, with one jittered point per cell and
 *  no two points closer than Cave Min Point Spacing allows: a point is inside a tunnel when it's within the tunnel's
 *  radius of an edge, where three cells meet. Some cells are hollow: open caves the size of the cell, under a roof of
 *  rock, that the tunnels along their edges and from their corners lead into. Noise bends the caves, varies the
 *  tunnels' width and roughens the walls with sharp ridges, and the caves reach from just below the ground down
 *  without end.
 *
 *  Immutable after construction and safe to use from any thread. Every value depends only on the settings, the
 *  seed and the position asked about, never on what was generated before or on thread timing, so every machine
 *  builds identical terrain. It uses its own seeded noise in double precision because FMath::PerlinNoise2D works
 *  in float, can't be seeded and repeats every 256 units, which an endless world would show.
 */
class FRafTerrainField
{
public:

	/** Cave distance where there are no caves */
	static constexpr double FarFromCaves = 1.0e6;

	/**
	 *  Spacing of the world-aligned grid chunks sample cave distances on, blending between its points. Tunnels are
	 *  meters wide, so this keeps their shape at a fraction of the cost of sampling every point. Far chunks, with
	 *  coarser cells, use a multiple of it (see FRafTerrainGrid::GetLayout).
	 */
	static constexpr double CaveGridStep = 200.0;

	/** Builds the field for Seed. Settings that contradict each other, such as a minimum above a maximum, are corrected. */
	FRafTerrainField(const FRafTerrainSettings& InSettings, int32 InSeed);

	/** Returns the height of the ground at X, Y, ignoring caves */
	double GetGroundHeight(double X, double Y) const;

	/** The points of a box of Voronoi cells, found once so that the many cave lookups of a chunk can share them */
	struct FCaveCells
	{
		/** One cell: its point, unless the point gave way to a neighbour's (see Cave Min Point Spacing), and whether it's hollow */
		struct FCell
		{
			FVector Point = FVector::ZeroVector;
			bool bHasPoint = false;
			bool bHollow = false;
		};

		int64 FirstX = 0;
		int64 FirstY = 0;
		int64 FirstZ = 0;
		int32 CountX = 0;
		int32 CountY = 0;
		int32 CountZ = 0;
		TArray<FCell> Cells;
	};

	/** Finds the cells that GetCaveDistance can look at for any position from Min to Max, to pass to it */
	void GatherCaveCells(const FVector& Min, const FVector& Max, FCaveCells& OutCells) const;

	/**
	 *  Returns how far Position is from the nearest cave wall: negative inside a tunnel or a hollow cell, positive in rock, and
	 *  FarFromCaves where there are no caves. GroundHeight must be GetGroundHeight at Position's X and Y. Exact but
	 *  slow, so chunks sample it on a grid of CaveGridStep (see RafTerrainMesher). Cells, from GatherCaveCells for a box
	 *  around Position, saves finding the cell points again; the result is the same with or without it.
	 */
	double GetCaveDistance(const FVector& Position, double GroundHeight, const FCaveCells* Cells = nullptr) const;

	/** Returns the density at Position from the ground height at its X and Y (GetGroundHeight) and its cave distance */
	double GetDensity(const FVector& Position, double GroundHeight, double CaveDistance) const;

	/** Returns the seed the field was built with */
	int32 GetSeed() const { return Seed; }

	/** Returns the settings the field was built with, after corrections */
	const FRafTerrainSettings& GetSettings() const { return Settings; }

private:

	/** Returns where the jittered point of Voronoi cell CellX, CellY, CellZ lies, if the cell keeps it */
	FVector GetCandidatePoint(int64 CellX, int64 CellY, int64 CellZ) const;

	/**
	 *  Returns whether cell CellX, CellY, CellZ keeps its point Candidate: false when a neighbour's point is closer than
	 *  the minimum spacing and has a higher priority. Neighbours that give way still count, so the points that are
	 *  kept are never too close, and each cell decides from its neighbours alone.
	 */
	bool KeepsCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FVector& Candidate) const;

	/** Returns whether cell CellX, CellY, CellZ is hollow, from Cave Hollow Cell Chance. Only matters for a cell that keeps its point. */
	bool IsHollowCell(int64 CellX, int64 CellY, int64 CellZ) const;

	/**
	 *  Sets OutPoint to the point of cell CellX, CellY, CellZ and bOutHollow to whether the cell is hollow, from Cells when
	 *  they hold it, and returns whether the cell has a point
	 */
	bool GetCellPoint(int64 CellX, int64 CellY, int64 CellZ, const FCaveCells* Cells, FVector& OutPoint, bool& bOutHollow) const;

	/** Settings after corrections */
	FRafTerrainSettings Settings;

	/** Seed the field was built with */
	int32 Seed = 0;

	/** Seeds of the separate noise layers, derived from Seed */
	uint64 HillSeed = 0;
	uint64 MountainSeed = 0;
	uint64 MountainMaskSeed = 0;
	uint64 CaveSeed = 0;
	uint64 CaveBendSeed = 0;
	uint64 CaveWidthSeed = 0;
	uint64 CavePrioritySeed = 0;
	uint64 CaveRidgeSeed = 0;
	uint64 CaveHollowSeed = 0;

	/** Layers of cells searched above and below a point's own for its nearest cell points */
	int32 CaveVerticalReach = 1;

	/** Closest two cell points may come, in centimeters, from Cave Min Point Spacing */
	double CaveMinPointDistance = 0.0;
};
