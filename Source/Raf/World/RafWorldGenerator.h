#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafBiomeField.h"
#include "RafTerrainField.h"
#include "Tasks/Task.h"
#include "RafWorldGenerator.generated.h"

class UDynamicMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class URafBiomeLibrary;
class UTexture2D;
struct FRafTerrainChunkLayout;
struct FRafTerrainChunkMesh;

/**
 *  Generates the endless, static terrain at runtime from a seed. Place one in a level, as the Blueprint
 *  BP_WorldGenerator, which sets the terrain material.
 *
 *  The server picks the seed at play start and replicates it, and every machine builds the same terrain from it. Only
 *  the seed replicates: the chunks are built by each machine for itself and never sent. Each machine generates
 *  visible terrain within Generation Radius of its local players, and hidden, collision-only terrain within Collision
 *  Radius of what it simulates without seeing: on the server other players, and on every machine vehicles. Both
 *  radii reach in every direction, up and down too.
 *
 *  The world is generated in chunks: cubes Chunk Size on each side, so it has no top or bottom. Chunks of only water
 *  or only rock have nothing to show and get no component. Worker threads build each chunk with marching cubes
 *  (RafTerrainMesher), and the generator adds a few finished ones per frame as Dynamic Mesh Components. They're Static
 *  ground with the BlockAll collision preset. Every machine names
 *  them after their coordinates and makes them addressable by name. So when the network refers to a chunk, for
 *  example as the ground under a character, each machine finds its own copy of it.
 *
 *  Past Detail Radius, out to Generation Radius, far chunks draw the terrain instead: FarScale chunks wide, with cells
 *  FarScale times bigger, so each holds as many cells as a near chunk. They have no collision and no network name, and
 *  skirts hide the cracks where they meet near chunks. The world is divided into blocks the size of a far chunk, and
 *  each shows either its far chunk or all its near chunks. It switches only once the other side is ready, so no hole
 *  opens.
 *
 *  With a Biome Library, the workers also paint each chunk with the surfaces of its biomes (RafTerrainMesher::PaintChunk),
 *  and the generator gives the terrain material the surface table to read them from. See Source/Raf/Biomes/README.md.
 */
UCLASS(Abstract)
class ARafWorldGenerator : public AActor
{
	GENERATED_BODY()

	/** Static root that the static terrain chunks attach to. The generator itself never moves. */
	UPROPERTY(VisibleAnywhere, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USceneComponent> Root;

public:

	/** Constructor */
	ARafWorldGenerator();

	/** Shape of the terrain. It must be the same on every machine, so set it in the Blueprint or the level, not during play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World")
	FRafTerrainSettings Terrain;

	/**
	 *  Material of the terrain. The mesh has normals and UV0, in meters along world X and Y, but no tangents, so a
	 *  world-aligned (triplanar) material suits it best. Without one, the engine's default material shows. With a Biome
	 *  Library, the generator gives it the surface table (texture parameter SurfaceTable, scalar SurfaceTableWidth), UV1
	 *  and UV2 hold the table columns each triangle mixes, and vertex color their weights; M_Terrain reads them.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World")
	TObjectPtr<UMaterialInterface> TerrainMaterial;

	/**
	 *  Sea level, depth zones, biomes and surfaces, which paint the terrain and answer URafBiomeSubsystem's questions.
	 *  Without one the world has no biomes and the terrain shows Terrain Material as it is. Like the terrain settings,
	 *  it must be the same on every machine.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World")
	TObjectPtr<URafBiomeLibrary> BiomeLibrary;

	/** Name of the terrain material's texture parameter that gets the surface table */
	static const FName SurfaceTableParameterName;

	/** Name of the terrain material's scalar parameter that gets the surface table's width, in columns */
	static const FName SurfaceTableWidthParameterName;

	/** Seed for new worlds instead of a random one. 0 picks a random seed for each new world. The raf.World.Seed console variable overrides it, and a saved world always keeps its own seed. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World")
	int32 FixedSeed = 0;

	/** Size of a chunk, the cube of terrain the world is generated, loaded and removed in. Rounded down to a multiple of Cell Size. Must be the same on every machine. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="800", ClampMax="12800"))
	int32 ChunkSize = 3200;

	/**
	 *  Size of the cells the surface is built from. Smaller cells give more detail and cost more to generate, draw and
	 *  collide with: the triangle count grows with the square of how many cells fit in a meter, so 2 m cells make about
	 *  four times as many triangles as 4 m cells. Must be the same on every machine.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="25", ClampMax="800"))
	int32 CellSize = 400;

	/**
	 *  Lights each terrain triangle as one flat face, so the rock shows hard facets and edges instead of smooth curves.
	 *  It costs the same as smooth shading: the engine draws every triangle of a dynamic mesh with its own three
	 *  vertices either way. Only the look changes, so machines may differ.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation")
	bool bFlatShading = true;

	/**
	 *  Terrain is generated and shown within this distance of each local player, in every direction. There's no terrain
	 *  beyond it, so fog should hide the edge. Past Detail Radius, far chunks draw it. The number of chunks grows with
	 *  the cube of this radius.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="3200"))
	float GenerationRadius = 15000.0f;

	/**
	 *  Within this distance of each local player, in every direction, the terrain has full detail and collision. Beyond
	 *  it, out to Generation Radius, far chunks draw it: twice as wide, with cells twice as big, and no collision. Near
	 *  chunks reach as far as the smaller of the two radii. Keep that at least the distance at which characters
	 *  replicate (150 m by default), so a client has built the ground under every character it sees. At Generation
	 *  Radius or more there are no far chunks.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="3200"))
	float DetailRadius = 20000.0f;

	/** Hidden, collision-only terrain is kept within this distance, in every direction, of what a machine simulates without seeing: on the server other players, and on every machine vehicles */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="3200"))
	float CollisionRadius = 9600.0f;

	/**
	 *  A chunk is removed only once it's this much farther away than the radius that loaded it, and a block turns back
	 *  from near chunks to its far chunk only this far past Detail Radius, so moving back and forth doesn't rebuild them
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="cm", ClampMin="0"))
	float UnloadMargin = 6400.0f;

	/** Most chunks building at once on worker threads */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(ClampMin="1", ClampMax="64"))
	int32 MaxBuildingChunks = 8;

	/** Most finished chunks added to the world per frame. Higher fills the world in faster; lower avoids hitches. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(ClampMin="1", ClampMax="64"))
	int32 MaxChunksAddedPerFrame = 4;

	/** How often the generator works out which chunks are needed */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Generation", meta=(Units="s", ClampMin="0.02"))
	float StreamingInterval = 0.2f;

	/** Returns the seed the terrain is built from, or 0 until the server's seed has arrived */
	UFUNCTION(BlueprintPure, Category="World")
	int32 GetSeed() const { return Seed; }

	/** Returns the terrain field, or null until the seed is known */
	TSharedPtr<const FRafTerrainField> GetTerrainField() const { return Field; }

	/** Returns the compiled biomes, or null without a Biome Library or until the seed is known */
	TSharedPtr<const FRafBiomeField> GetBiomeField() const { return BiomeField; }

	/**
	 *  Compiles the Biome Library again and repaints every chunk on this machine, so edits to biome assets show during
	 *  play. Returns what it did, for raf.Biomes.Rebuild.
	 */
	FString RebuildBiomes();

	/** How many near chunks a far chunk spans along each side, and how many times bigger its cells are */
	static constexpr int32 FarScale = 2;

	/** Returns the chunk size in use: Chunk Size rounded down to a multiple of Cell Size. 0 before play starts. */
	int32 GetActiveChunkSize() const { return ActiveChunkSize; }

	/** Returns the cell size in use. 0 before play starts. */
	int32 GetActiveCellSize() const { return ActiveCellSize; }

	/** Returns how near chunks are built, or with bFar far chunks. Its sizes are 0 before play starts. */
	FRafTerrainChunkLayout GetChunkLayout(bool bFar) const;

	/** Returns the coordinates of the near chunk containing Location, or with bFar of the far chunk */
	FIntVector GetChunkAt(const FVector& Location, bool bFar = false) const;

	/** Returns the first world generator in World, or null */
	static ARafWorldGenerator* Find(const UWorld* World);

	/** Adds finished chunks, works out which chunks are needed, and starts building them */
	virtual void Tick(float DeltaSeconds) override;

	/** Replicates the seed */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Checks the sizes, and on the server picks the seed and starts generating */
	virtual void BeginPlay() override;

	/** Removes every chunk */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Seed every machine builds the terrain from. The server picks it at play start. Replicated; 0 until it arrives. */
	UPROPERTY(ReplicatedUsing=OnRep_Seed, VisibleInstanceOnly, Transient, Category="World")
	int32 Seed = 0;

	/** Starts generating once the server's seed arrives */
	UFUNCTION()
	void OnRep_Seed();

private:

	/** A place this machine needs terrain around */
	struct FSource
	{
		FVector Location = FVector::ZeroVector;
		double Radius = 0.0;
		/** Whether a local player sees around it; otherwise its terrain is collision only */
		bool bVisible = false;
	};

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

	/** A chunk waiting for a free worker */
	struct FQueuedChunk
	{
		FIntVector Key = FIntVector::ZeroValue;
		bool bVisible = false;
		bool bFar = false;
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

	/**
	 *  A cube of the world one far chunk wide, within Generation Radius of a local player. It shows either its far chunk
	 *  or its near chunks, and keeps showing one until the other is ready.
	 */
	struct FBlock
	{
		/** Whether a local player is near enough for near chunks. It turns back to far only past Unload Margin. */
		bool bNear = false;
		/** What the block shows now */
		EBlockShown Shown = EBlockShown::Nothing;
	};

	/** The coordinates of the near chunks in one block */
	using FNearChunksOfBlock = TArray<FIntVector, TInlineAllocator<FarScale * FarScale * FarScale>>;

	/** Picks the seed on the server, and sets OutSource to where it came from, for the log */
	int32 ChooseSeed(FString& OutSource) const;

	/** Builds the terrain field for the current seed and starts streaming chunks, unless it already has */
	void StartGenerating();

	/**
	 *  Compiles the Biome Library for the current seed, makes the surface table and the terrain material instance, and
	 *  hands the biomes to URafBiomeSubsystem. Chunks painted before are repainted when they're next added or by
	 *  RepaintChunks.
	 */
	void BuildBiomes();

	/** Repaints every chunk this machine has with the current biomes and view, without touching their collision */
	void RepaintChunks();

	/** Returns the material chunks use: the terrain material instance with the surface table, or else Terrain Material */
	UMaterialInterface* GetChunkMaterial() const;

	/** Removes every chunk and drops the queue. Running builds finish on their own and are thrown away. */
	void ClearChunks();

	/** Lists the places this machine needs terrain around */
	void GatherSources(TArray<FSource>& OutSources) const;

	/** Works out which chunks are needed: removes the ones nobody is near, shows or hides the rest, and queues missing ones nearest first */
	void UpdateStreaming();

	/** Starts building queued chunks while workers are free */
	void LaunchQueuedChunks();

	/** Adds up to Max Chunks Added Per Frame finished chunks to the world, nearest first */
	void AddFinishedChunks();

	/** Creates the component that shows a finished chunk, and collides with it unless it's far */
	UDynamicMeshComponent* CreateChunkComponent(FRafTerrainChunkMesh& ChunkMesh, bool bVisible, bool bFar);

	/** Destroys a chunk's component and frees its name, so the chunk can come back under the same name */
	void DestroyChunkComponent(UDynamicMeshComponent* Component);

	/** Returns the name every machine gives the component of the near chunk at Chunk, such as TerrainChunk_12_-3_-1, or with bFar of the far chunk, such as TerrainFarChunk_6_-2_-1 */
	static FName GetChunkComponentName(const FIntVector& Chunk, bool bFar);

	/** Removes the near chunk at Key, or with bFar the far chunk, or marks it to be thrown away if it's still building */
	void RemoveChunk(const FIntVector& Key, bool bFar);

	/** Returns the near chunks this machine has, or with bFar the far chunks */
	TMap<FIntVector, FChunk>& GetChunks(bool bFar) { return bFar ? FarChunks : Chunks; }
	const TMap<FIntVector, FChunk>& GetChunks(bool bFar) const { return bFar ? FarChunks : Chunks; }

	/** Returns whether Detail Radius leaves room for far chunks */
	bool UsesFarChunks() const { return DetailRadius < GenerationRadius; }

	/** Returns the width of a near chunk, or with bFar of a far chunk */
	double GetChunkWidth(bool bFar) const { return static_cast<double>(ActiveChunkSize) * (bFar ? FarScale : 1); }

	/** Returns the coordinates of the block that holds the near chunk at NearChunk, which are its far chunk's */
	static FIntVector GetBlockOf(const FIntVector& NearChunk);

	/** Returns the coordinates of the near chunks in the block at Block */
	static FNearChunksOfBlock GetNearChunksOf(const FIntVector& Block);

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

	/** Returns the world position of the lowest corner of the near chunk at Key, or with bFar of the far chunk */
	FVector GetChunkOrigin(const FIntVector& Key, bool bFar = false) const;

	/** Returns the distance from Location to the nearest point of the near chunk at Key, or with bFar of the far chunk */
	double GetDistanceToChunk(const FVector& Location, const FIntVector& Key, bool bFar = false) const;

	/** Returns the distance from the near chunk at Key, or with bFar the far chunk, to the nearest source */
	double GetDistanceToNearestSource(const FIntVector& Key, bool bFar) const;

	/** Draws the chunks and lists the counts on screen, for raf.World.Debug */
	void DrawDebug() const;

	/** Draws points inside the caves around the local player, for raf.World.DebugCaves */
	void DrawCaveDebug();

	/** The terrain's shape for the current seed; null until the seed is known */
	TSharedPtr<const FRafTerrainField> Field;

	/** Points inside the caves for raf.World.DebugCaves, found around CaveDebugCenter in CaveDebugField */
	TArray<FVector> CaveDebugPoints;
	FVector CaveDebugCenter = FVector::ZeroVector;
	TWeakPtr<const FRafTerrainField> CaveDebugField;

	/** The biomes for the current seed; null without a Biome Library or until the seed is known */
	TSharedPtr<const FRafBiomeField> BiomeField;

	/** The surface table the terrain material reads, made from BiomeField */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SurfaceTable;

	/** Terrain Material with the surface table set, which every chunk uses */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TerrainMaterialInstance;

	/** What chunks are painted with: the surfaces, or a debug view */
	ERafBiomeView PaintView = ERafBiomeView::Surfaces;

	/** Goes up whenever the biomes or the view change, so chunks built before are repainted when they're added */
	int32 PaintVersion = 0;

	/** Near chunks this machine has or is building, empty ones included */
	TMap<FIntVector, FChunk> Chunks;

	/** Far chunks this machine has or is building, empty ones included, by block */
	TMap<FIntVector, FChunk> FarChunks;

	/** Blocks within Generation Radius of a local player, while there are far chunks */
	TMap<FIntVector, FBlock> Blocks;

	/** Chunks waiting for a free worker, nearest first, and the next one to start */
	TArray<FQueuedChunk> Queue;
	int32 QueueIndex = 0;

	/** Sources from the last streaming update */
	TArray<FSource> Sources;

	/** Chunk and cell sizes in use, checked at play start */
	int32 ActiveChunkSize = 0;
	int32 ActiveCellSize = 0;

	/** Seconds until the next streaming update */
	float StreamingCountdown = 0.0f;

	/** Number of chunks building on worker threads */
	int32 BuildingCount = 0;

	/** Totals for the log and raf.World.Debug: every chunk built, the far ones among them, and the ones with a surface */
	int32 BuiltCount = 0;
	int32 FarBuiltCount = 0;
	double TotalBuildSeconds = 0.0;
	int32 MeshedCount = 0;
	double MeshedBuildSeconds = 0.0;
	double GenerationStartTime = 0.0;
	bool bReportedFirstArea = false;
	bool bReportedRejectedTriangles = false;
};
