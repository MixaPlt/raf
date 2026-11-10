#pragma once

#include "CoreMinimal.h"
#include "RafBiomeField.h"
#include "RafTerrainGrid.h"
#include "RafTerrainStreaming.h"
#include "Tasks/Task.h"

class AActor;
class FRafTerrainField;
class UDynamicMeshComponent;
class UMaterialInterface;
class USceneComponent;
struct FRafTerrainChunkMesh;

/** What chunks are built, painted and added with. The world generator hands it over each time. */
struct FRafTerrainChunkContext
{
	/** The actor that owns the chunks' components, and names them in the log */
	AActor* Owner = nullptr;

	/** The component chunk components attach to */
	USceneComponent* Root = nullptr;

	/** How the world is cut into chunks */
	FRafTerrainGrid Grid;

	/** The terrain's shape */
	TSharedPtr<const FRafTerrainField> Field;

	/** The biomes chunks are painted with, or null to leave them unpainted */
	TSharedPtr<const FRafBiomeField> Biomes;

	/** What chunks are painted with: the surfaces, or a debug view */
	ERafBiomeView View = ERafBiomeView::Surfaces;

	/** Goes up whenever the biomes or the view change, so a chunk painted for an older one is painted again when it's added */
	int32 PaintVersion = 0;

	/** The material every chunk uses, or null for the engine's default */
	UMaterialInterface* Material = nullptr;
};

/** Totals for the log and raf.World.Debug */
struct FRafTerrainBuildStats
{
	/** Chunks built, empty ones included */
	int32 BuiltCount = 0;

	/** Far chunks among them */
	int32 FarBuiltCount = 0;

	/** Seconds all of them took on worker threads */
	double TotalBuildSeconds = 0.0;

	/** Chunks built with a surface */
	int32 MeshedCount = 0;

	/** Seconds those took on worker threads */
	double MeshedBuildSeconds = 0.0;
};

/**
 *  The terrain chunks a machine has, near and far: which exist, which are building on worker threads and which wait
 *  for one, and what each block of the world shows. Apply brings them in line with what the sources want, LaunchBuilds
 *  starts the builds, and AddFinished turns finished builds into components.
 *
 *  A block, one far chunk wide, shows either its far chunk or all its near chunks, and switches only once the other
 *  side is ready, so no hole opens. Near chunks outside every block are there only to collide with, and stay hidden.
 */
class FRafTerrainChunks
{
public:

	/** A chunk this machine has or is building */
	struct FChunk
	{
		/** The build on a worker thread, while it runs */
		UE::Tasks::TTask<TSharedPtr<FRafTerrainChunkMesh>> Task;
		/** The chunk's component once added. Stays null for a chunk with no surface. */
		TWeakObjectPtr<UDynamicMeshComponent> Component;
		/** World bounds of the chunk's mesh, for debug drawing */
		FBox Bounds = FBox(ForceInit);
		/** Hash of the chunk's mesh, for checking that machines agree */
		uint32 Hash = 0;
		/** Number of triangles in the chunk's mesh */
		int32 TriangleCount = 0;
		/** Whether a worker thread is building the chunk */
		bool bBuilding = false;
		/** Whether local players see the chunk. Collision-only chunks are hidden. */
		bool bVisible = false;
		/** The chunk is no longer needed and goes away when its build finishes, since a build can't be cancelled */
		bool bDiscard = false;
	};

	/**
	 *  Brings the chunks in line with Wants: drops the blocks and chunks nobody needs any more, shows or hides the rest,
	 *  switches blocks whose other side is ready, and queues the missing chunks, nearest first
	 */
	void Apply(const FRafTerrainWants& Wants, bool bUsesFarChunks);

	/** Starts building queued chunks on worker threads while fewer than MaxBuilding are building */
	void LaunchBuilds(const FRafTerrainChunkContext& Context, int32 MaxBuilding);

	/**
	 *  Adds up to MaxAdded finished chunks to the world, nearest to Sources first, and throws away the ones no longer
	 *  needed. Returns whether any build had finished.
	 */
	bool AddFinished(const FRafTerrainChunkContext& Context, bool bUsesFarChunks, TConstArrayView<FRafTerrainSource> Sources, int32 MaxAdded);

	/**
	 *  Repaints every chunk with Context's biomes and view, without touching their collision, and gives them its
	 *  material. Returns how many it repainted.
	 */
	int32 Repaint(const FRafTerrainChunkContext& Context);

	/** Removes every chunk and drops the queue. Running builds finish on their own and are thrown away. */
	void Clear();

	/** Returns the chunks of Lod this machine has or is building, empty ones included */
	const TMap<FIntVector, FChunk>& GetMap(ERafTerrainLod Lod) const { return Lod == ERafTerrainLod::Far ? FarChunks : NearChunks; }

	/** Returns whether the block at Block wanted its near chunks at the last update */
	bool IsBlockNear(const FIntVector& Block) const;

	/** Returns how many chunks wait in the queue for a free worker */
	int32 GetQueuedCount() const { return Queue.Num() - QueueIndex; }

	/** Returns whether nothing is building or queued */
	bool IsIdle() const { return BuildingCount == 0 && QueueIndex >= Queue.Num(); }

	/** Returns the totals of every chunk built so far */
	const FRafTerrainBuildStats& GetStats() const { return Stats; }

	/**
	 *  Builds the chunk at Key with Layout (RafTerrainMesher), paints it with View when Biomes isn't null
	 *  (RafTerrainPainter), and times both. Safe to call on any thread, and the result depends only on the arguments.
	 */
	static TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, const FIntVector& Key, const FRafTerrainChunkLayout& Layout);

private:

	/** A chunk waiting for a free worker */
	struct FQueuedChunk
	{
		FIntVector Key = FIntVector::ZeroValue;
		bool bVisible = false;
		ERafTerrainLod Lod = ERafTerrainLod::Near;
	};

	/** What a block shows */
	enum class EBlockShown : uint8
	{
		/** Neither, yet */
		Nothing,
		/** Its far chunk */
		Far,
		/** Its near chunks */
		Near
	};

	/** A block within Generation Radius of a local player, while there are far chunks */
	struct FBlock
	{
		/** Whether a local player is near enough for near chunks. It turns back to far only past Unload Margin. */
		bool bNear = false;
		/** What the block shows now */
		EBlockShown Shown = EBlockShown::Nothing;
	};

	/** Returns the chunks of Lod this machine has or is building */
	TMap<FIntVector, FChunk>& GetMutableMap(ERafTerrainLod Lod) { return Lod == ERafTerrainLod::Far ? FarChunks : NearChunks; }

	/** Removes the chunk of Lod at Key, or marks it to be thrown away if it's still building */
	void RemoveChunk(const FIntVector& Key, ERafTerrainLod Lod);

	/**
	 *  Switches the block at Key to the side it should show once that side is ready: all its near chunks built, or its
	 *  far chunk. With nothing shown yet, near chunks appear one by one as they're added. Then shows or hides the block's
	 *  chunks to match, and drops the far chunk of a block that shows its near chunks.
	 */
	void ResolveBlock(const FIntVector& Key, FBlock& Block);

	/** Shows the block's far chunk or its near chunks, as Shown says, and hides the other */
	void ShowBlock(const FIntVector& Key, EBlockShown Shown);

	/** Shows or hides a chunk, now if it has its component and otherwise once it's added */
	static void SetChunkVisible(FChunk& Chunk, bool bVisible);

	/** Near chunks this machine has or is building, empty ones included */
	TMap<FIntVector, FChunk> NearChunks;

	/** Far chunks this machine has or is building, empty ones included, by block */
	TMap<FIntVector, FChunk> FarChunks;

	/** Blocks within Generation Radius of a local player, while there are far chunks */
	TMap<FIntVector, FBlock> Blocks;

	/** Chunks waiting for a free worker, nearest first, and the next one to start */
	TArray<FQueuedChunk> Queue;
	int32 QueueIndex = 0;

	/** Number of chunks building on worker threads */
	int32 BuildingCount = 0;

	/** Totals of every chunk built so far */
	FRafTerrainBuildStats Stats;

	/** Whether a chunk has reported dropping triangles; later ones don't report it again */
	bool bReportedRejectedTriangles = false;
};
