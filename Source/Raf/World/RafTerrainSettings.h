#pragma once

#include "CoreMinimal.h"
#include "RafTerrainSettings.generated.h"

/**
 *  Tunables for the generated terrain: hills and mountains for the ground, the caves carved through it, and the
 *  megastructures in the caves.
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
	 *  cells hollowed out whole. The tunnels form a lattice with four meeting at each junction (fewer where Cave Edge
	 *  Erase Chance erases some), from Cave Min Depth below the ground down without end.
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
	 *  Share of the tunnels erased at random, each by a hash of the three cells it runs between, so every machine erases
	 *  the same ones. A junction that loses most of its tunnels leaves a dead end, and a few pockets may be cut off from
	 *  the rest. 0 erases none.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="1"))
	float CaveEdgeEraseChance = 0.0f;

	/**
	 *  Chance that a Voronoi cell is hollow: the rock between its tunnels is gone, leaving one open cave the size of the
	 *  cell. A tunnel leads away from each of its corners unless Cave Edge Erase Chance erases it, and hollow neighbours
	 *  merge into bigger halls. 0 makes none.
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

	/**
	 *  Whether the caves hold megastructures. For now there is one kind: a small room with a sliding door, floating at the
	 *  point of a cave cell that is hollowed around it, so the tunnels along the cell's edges lead into its hall. Needs Caves.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructures")
	bool bMegastructures = true;

	/**
	 *  Size of the regions the caves are divided into for megastructures, each holding at most one, so roughly how far
	 *  apart they are. A region is a whole number of cave cells, the nearest to this along each axis, so each cell
	 *  belongs to one region. A room closer than half a region to a neighbouring region's room gives way when that
	 *  room ranks higher.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructures", meta=(Units="cm", ClampMin="10000", ClampMax="10000000"))
	float MegastructureSpacing = 200000.0f;

	/** Share of the regions that try to hold a megastructure. A region also goes without one when no cell it tries has room for it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructures", meta=(ClampMin="0", ClampMax="1"))
	float MegastructureChance = 1.0f;

	/**
	 *  Size of the pocket kept clear of rock around a room, along the room's length (X), width (Y) and height: a box with
	 *  flat walls, centered on its cave cell's point, with the room standing on its floor. The room's whole cell is
	 *  hollow, so the pocket only shows where rock would come near the room. Keep it at least one Cell Size bigger than
	 *  the room on every side and above it. A cell takes a room only where this pocket, stretched by the bend, keeps clear
	 *  of the widest tunnels along the cell's edges.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructures", meta=(Units="cm", ClampMin="100"))
	FVector MegastructurePocketSize = FVector(2100.0, 1500.0, 900.0);
};
