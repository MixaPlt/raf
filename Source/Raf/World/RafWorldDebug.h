#pragma once

#include "CoreMinimal.h"

class ARafWorldGenerator;
class FRafTerrainField;

/**
 *  The world generator's debug views, raf.World.Debug and raf.World.DebugCaves, and what they keep between frames.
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

	/** Points inside the caves for raf.World.DebugCaves, found around CaveCenter in CaveField */
	TArray<FVector> CavePoints;
	FVector CaveCenter = FVector::ZeroVector;
	TWeakPtr<const FRafTerrainField> CaveField;
};
