#pragma once

#include "CoreMinimal.h"

class ARafWorldGenerator;
class FRafTerrainField;

/**
 *  The world generator's debug views, raf.World.Debug, raf.World.DebugCaves, raf.World.DebugCaveGraph,
 *  raf.World.DebugOutposts and raf.World.DebugOutpostGrid, and what they keep between frames.
 *  ARafWorldGenerator holds one and draws it every frame; each view draws only while its console variable is on.
 */
class FRafWorldDebugViews
{
public:

	/** Draws the views that are on, for this frame */
	void Draw(const ARafWorldGenerator& Generator);

private:

	/** Draws the chunks and lists the counts on screen, for raf.World.Debug */
	void DrawChunks(const ARafWorldGenerator& Generator) const;

	/** Draws points inside the caves around the local player, for raf.World.DebugCaves */
	void DrawCaves(const ARafWorldGenerator& Generator);

	/** Draws the cave graph around the local player, for raf.World.DebugCaveGraph, where the caves look it up (Mode 1) or bent back into the world (Mode 2) */
	void DrawCaveGraph(const ARafWorldGenerator& Generator, int32 Mode);

	/** Draws the pockets the outpost plan carves around the local player, for raf.World.DebugOutposts */
	void DrawOutposts(const ARafWorldGenerator& Generator);

	/** Draws the outpost modules this machine has on their grid, with their sockets, for raf.World.DebugOutpostGrid */
	void DrawOutpostGrid(const ARafWorldGenerator& Generator) const;

	/** Points inside the caves for raf.World.DebugCaves, found around CaveCenter in CaveField */
	TArray<FVector> CavePoints;
	FVector CaveCenter = FVector::ZeroVector;
	TWeakPtr<const FRafTerrainField> CaveField;

	/** A line or a point raf.World.DebugCaveGraph draws */
	struct FGraphLine
	{
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		FColor Color = FColor::White;
	};
	struct FGraphPoint
	{
		FVector Position = FVector::ZeroVector;
		FColor Color = FColor::White;
		float Size = 0.0f;
	};

	/** What raf.World.DebugCaveGraph draws, found around GraphCenter in GraphField for GraphMode */
	TArray<FGraphLine> GraphLines;
	TArray<FGraphPoint> GraphPoints;
	FVector GraphCenter = FVector::ZeroVector;
	int32 GraphMode = 0;
	int32 GraphEdgeCount = 0;
	int32 GraphSiteCount = 0;
	/** Whether the cave cells were too small for the view to read its whole radius of them */
	bool bGraphRefused = false;
	TWeakPtr<const FRafTerrainField> GraphField;

	/** A planned room's pocket raf.World.DebugOutposts draws */
	struct FOutpostBox
	{
		FIntVector Region = FIntVector::ZeroValue;
		FVector Center = FVector::ZeroVector;
		FVector HalfSize = FVector::ZeroVector;
		bool bGaveWay = false;
	};

	/** What raf.World.DebugOutposts draws, found around OutpostCenter in OutpostField */
	TArray<FOutpostBox> OutpostBoxes;
	FVector OutpostCenter = FVector::ZeroVector;
	/** Whether the regions were too small for the view to read its whole radius of them */
	bool bOutpostsRefused = false;
	TWeakPtr<const FRafTerrainField> OutpostField;
};
