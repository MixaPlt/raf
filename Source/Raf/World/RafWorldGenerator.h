#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafTerrainChunks.h"
#include "RafTerrainField.h"
#include "RafTerrainGrid.h"
#include "RafTerrainStreaming.h"
#include "RafTerrainSurfaces.h"
#include "RafMegastructure.h"
#include "RafSaveable.h"
#include "RafSaveTypes.h"
#include "RafWorldDebug.h"
#include "RafWorldRecipe.h"
#include "RafWorldGenerator.generated.h"

class UMaterialInterface;
class URafBiomeLibrary;
class URafSaveComponent;

/**
 *  What players changed in one region's megastructure, kept by the world generator and saved with the world: the
 *  state the world save keeps for an actor, apart from its transform, which the megastructure plan decides
 */
USTRUCT()
struct FRafMegastructureState
{
	GENERATED_BODY()

	/** The region of the megastructure plan the megastructure stands in, which identifies it (see FRafMegastructurePlan) */
	UPROPERTY(SaveGame)
	FIntVector Region = FIntVector::ZeroValue;

	/** The megastructure's own SaveGame fields, written by URafWorldSaveGame::WriteFields */
	UPROPERTY(SaveGame)
	TArray<uint8> Fields;

	/**
	 *  The SaveGame fields of its components and of the actors attached to it, such as containers, switches or
	 *  creatures, those with a Raf Save of their own included, but not pawns that players control, by key: a
	 *  component's name, an attached actor's mount, and that actor's components after it (Mount.Component). Only actors
	 *  the megastructure's class makes again, each on a mount of its own, get theirs back.
	 */
	UPROPERTY(SaveGame)
	TArray<FRafSavedObject> Objects;
};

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
 *  The world is generated in chunks: cubes Chunk Size on each side, so it has no top or bottom. Past Detail Radius,
 *  out to Generation Radius, far chunks draw the terrain instead: FRafTerrainGrid::FarScale chunks wide, with cells as
 *  many times bigger, and without collision. The generator holds the settings and the seed, and each frame runs the
 *  parts that do the work:
 *  - RafTerrainStreaming works out where this machine needs terrain and which chunks that takes.
 *  - FRafTerrainChunks keeps the chunks, builds them on worker threads (RafTerrainMesher) and swaps near and far ones.
 *  - RafTerrainChunkComponent turns finished chunks into Static components with names every machine agrees on.
 *  - The recipe compiles the Biome Library, and FRafTerrainSurfaces gives the terrain material the surface table made
 *    from it. See Source/Raf/World/Biomes.md.
 *  - On the server, it spawns the megastructures that the field's megastructure plan puts near players
 *    (ARafMegastructure), and keeps their state for the world save, through its Raf Save. A loaded world gets back
 *    every megastructure it had spawned (OnRafLoaded).
 *  - FRafWorldDebugViews draws the world's debug views (raf.World.Debug and the others in RafWorldDebug).
 */
UCLASS(Abstract)
class ARafWorldGenerator : public AActor, public IRafSaveable
{
	GENERATED_BODY()

	/** Static root that the static terrain chunks attach to. The generator itself never moves. */
	UPROPERTY(VisibleAnywhere, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<USceneComponent> Root;

	/** Saves every megastructure the generator spawned, with its state, with the world, on the server; not the transform, which never changes */
	UPROPERTY(VisibleAnywhere, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafSaveComponent> Save;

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

	/**
	 *  What the server spawns where the megastructure plan puts a room (Megastructures in the terrain settings). Its
	 *  origin stands on the middle of its pocket's floor, and it must fit inside Megastructure Pocket Size, or rock
	 *  shows inside it. Saved worlds get the class set here, since a room's state is saved, not the room itself.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Megastructures")
	TSubclassOf<ARafMegastructure> MegastructureClass;

	/**
	 *  Distance from a player or vehicle within which the server spawns the planned rooms, which stay once spawned. Keep
	 *  it at least the clients' Generation Radius plus Unload Margin, so no player sees an empty pocket.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="World|Megastructures", meta=(Units="cm", ClampMin="0"))
	float MegastructureSpawnRadius = 60000.0f;

	/** Returns the seed the terrain is built from, or 0 until the server's seed has arrived */
	UFUNCTION(BlueprintPure, Category="World")
	int32 GetSeed() const { return Seed; }

	/** Returns the terrain field, or null until the seed is known */
	TSharedPtr<const FRafTerrainField> GetTerrainField() const { return Field; }

	/** Returns what the terrain is generated from, with a hash every machine should share. Empty until the seed is known. */
	const FRafWorldRecipe& GetRecipe() const { return Recipe; }

	/**
	 *  Compiles the Biome Library again into a new recipe and field, with the playing terrain and grid, and repaints
	 *  every chunk on this machine, so edits to biome assets show during play. Returns what it did, for
	 *  raf.World.RebuildBiomes.
	 */
	FString RebuildBiomes();

	/** Returns how the world is cut into chunks: Chunk Size rounded down to a multiple of Cell Size. Its sizes are 0 before play starts. */
	const FRafTerrainGrid& GetGrid() const { return Grid; }

	/** Returns the chunks this machine has, for the debug views */
	const FRafTerrainChunks& GetChunks() const { return Chunks; }

	/** Returns the first world generator in World, or null */
	static ARafWorldGenerator* Find(const UWorld* World);

	/**
	 *  On the server, returns the megastructure standing in the megastructure plan's region Region, spawning it first,
	 *  with what players changed in it, when the plan has a room there. Null on clients, before the seed, and where
	 *  the plan has no room.
	 */
	ARafMegastructure* GetOrSpawnMegastructure(const FIntVector& Region);

	/**
	 *  On the server, keeps Megastructure's state under its region for the world save: its SaveGame fields and those of
	 *  its components and attached actors. Every megastructure the generator spawns is kept this way, so a loaded world
	 *  brings them all back.
	 */
	void StoreMegastructureState(ARafMegastructure& Megastructure);

	/** After the world save restored the megastructures' states: spawns every megastructure the world had spawned, with its state */
	virtual void OnRafLoaded_Implementation() override;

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

	/** Picks the seed on the server, and sets OutSource to where it came from, for the log */
	int32 ChooseSeed(FString& OutSource) const;

	/** Builds the terrain field for the current seed and starts streaming chunks, unless it already has */
	void StartGenerating();

	/**
	 *  Makes the surface table and the terrain material instance from Field's biomes, and hands Field and BiomeAssets,
	 *  the assets the biomes refer to, to URafBiomeSubsystem. Chunks painted before are repainted when they're next
	 *  added or by RepaintChunks.
	 */
	void UseBiomes(const FRafBiomeAssets& BiomeAssets);

	/** Repaints every chunk this machine has with the current biomes and view, without touching their collision */
	void RepaintChunks();

	/** Lists this machine's sources, works out what they want, and brings the chunks in line */
	void UpdateStreaming();

	/** On the server, spawns the planned megastructures within Megastructure Spawn Radius of the sources */
	void UpdateMegastructures();

	/** On the server, right before the world save gathers its records: brings every spawned megastructure's kept state up to date */
	void RefreshMegastructureStates();

	/** Logs, once per seed, when the terrain around the players is first ready */
	void ReportFirstArea();

	/** Returns the radii from the settings */
	FRafTerrainRadii GetRadii() const;

	/** Returns what chunks are built, painted and added with now */
	FRafTerrainChunkContext GetChunkContext();

	/** The terrain's shape for the current seed, with the layers generated from it; null until the seed is known */
	TSharedPtr<const FRafTerrainField> Field;

	/** What Field was built from: everything the terrain and its biomes are generated from */
	FRafWorldRecipe Recipe;

	/** How the world is cut into chunks, from the sizes checked at play start */
	FRafTerrainGrid Grid;

	/** The surface table made from Field's biomes, the terrain material instance that reads it, and the paint view */
	UPROPERTY(Transient)
	FRafTerrainSurfaces Surfaces;

	/** The chunks this machine has or is building */
	FRafTerrainChunks Chunks;

	/** Sources from the last streaming update */
	TArray<FRafTerrainSource> Sources;

	/** raf.World.Debug and raf.World.DebugCaves */
	FRafWorldDebugViews DebugViews;

	/** Seconds until the next streaming update */
	float StreamingCountdown = 0.0f;

	/** When the current seed's terrain started generating, for the log */
	double GenerationStartTime = 0.0;

	/** Whether the log has said that the terrain around the players is ready */
	bool bReportedFirstArea = false;

	/** Whether this generator has logged that Megastructure Spawn Radius takes in too many regions, which it does once */
	bool bReportedRefusedRooms = false;

	/** Its binding to URafSaveSubsystem::OnGatheringWorld, on the server */
	FDelegateHandle GatheringWorldHandle;

	/** The megastructures this server spawned, by region; they stay for the rest of play */
	TMap<FIntVector, TWeakObjectPtr<ARafMegastructure>> Megastructures;

	/**
	 *  The state of every megastructure the world has spawned, by region, which the world save keeps through Save. Kept
	 *  when one spawns, whenever it reports a change, and brought up to date right before every save.
	 */
	UPROPERTY(SaveGame)
	TArray<FRafMegastructureState> MegastructureStates;
};
