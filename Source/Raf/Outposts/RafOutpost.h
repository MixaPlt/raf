#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafOutpostGrid.h"
#include "RafOutpost.generated.h"

class ARafOutpostInsert;
class ARafOutpostModule;
class ARafOutpostPart;
class URafOutpostGridViewComponent;
class URafSaveComponent;

/** One module of an outpost's layout: which module, and where it stands on the outpost's grid */
USTRUCT(BlueprintType)
struct FRafOutpostModulePlacement
{
	GENERATED_BODY()

	/** The module to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	TSubclassOf<ARafOutpostModule> ModuleClass;

	/** The grid cell the module's origin cell goes on. Cell (0,0,0) is on the outpost's origin. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	FIntVector Cell = FIntVector::ZeroValue;

	/** How many quarter turns of yaw the module is turned, about its origin cell */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module", meta=(ClampMin="0", ClampMax="3"))
	int32 Turns = 0;
};

/** One insert of an outpost: what stands in the opening on one face of its grid, such as a door */
USTRUCT(BlueprintType)
struct FRafOutpostInsertPlacement
{
	GENERATED_BODY()

	/** The insert to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	TSubclassOf<ARafOutpostInsert> InsertClass;

	/** A grid cell on either side of the face */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	FIntVector Cell = FIntVector::ZeroValue;

	/** The face of that cell the insert stands on. On a wall, the insert's X points away from the cell, except an adapter's, which points away from its Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	ERafGridFace Face = ERafGridFace::PosX;
};

/**
 *  An outpost's Layout and Inserts placed on its grid, worked out once for spawning, the editor's preview,
 *  the layout check and the debug views: the module that fills each cell, the sockets and insert on each face, the
 *  modules and inserts to spawn, and what's wrong with the layout.
 *
 *  Left out: a module or insert without a class, a module with its origin on an earlier module's, since a mount is
 *  named after that cell, an insert on a face an earlier insert is listed on, and an insert that doesn't fit its face's
 *  sockets. Modules that share another cell both stand, and the cell counts as the first one's.
 */
struct FRafPlacedLayout
{
	/** A module's socket in the outpost's cells */
	struct FSocket
	{
		/** The socket, moved and turned with its module */
		FRafOutpostSocket Socket;

		/** Its module's index in the layout; INDEX_NONE where there's no socket */
		int32 Module = INDEX_NONE;
	};

	/** What a face between two cells holds */
	struct FFace
	{
		/** Its sockets: the one on the cell whose PosX, PosY or Up face it is, then the one on the cell across */
		FSocket Sockets[2];

		/** The first insert listed on it, by its index in Inserts; INDEX_NONE for none */
		int32 InsertIndex = INDEX_NONE;

		/** That insert's class defaults, where it stands; null where it's left out */
		const ARafOutpostInsert* Insert = nullptr;

		/** Returns the socket on the cell whose face Face it is, or null */
		const FRafOutpostSocket* GetSocket(ERafGridFace Face) const;

		/** Returns whether it has a socket on both sides and they connect, through its insert if any (RafOutpostGrid::Connect) */
		bool IsConnected() const;
	};

	/** A module or insert to spawn */
	struct FPart
	{
		/** Its class */
		UClass* Class = nullptr;

		/** The name of the mount it stands on, which names its saved state */
		FName MountName;

		/** Where it stands, relative to the outpost */
		FTransform Transform;
	};

	/** Places Layout and Inserts on the grid */
	FRafPlacedLayout(const TArray<FRafOutpostModulePlacement>& Layout, const TArray<FRafOutpostInsertPlacement>& Inserts);

	/** The module filling each cell, by its index in the layout */
	TMap<FIntVector, int32> ModuleByCell;

	/** Each face with a socket or an insert listed on it, by RafOutpostGrid::GetFaceKey */
	TMap<FIntVector, FFace> Faces;

	/** The modules and inserts to spawn, modules first */
	TArray<FPart> Parts;

	/** What's wrong with the layout: the editor's check reports them, and the server logs them when it spawns the parts */
	TArray<FText> Errors;

	/** What may be a mistake, reported the same way: sockets that meet without connecting */
	TArray<FText> Warnings;

	/** How many modules and inserts it placed */
	int32 ModuleCount = 0;
	int32 InsertCount = 0;
};

/**
 *  An outpost in the caves, built from modules (ARafOutpostModule). Its Layout lists them, each on a cell of the
 *  outpost's grid (README.md); a Blueprint sets it by hand until generation fills it.
 *
 *  The world generator spawns one on the server where the outpost plan (FRafOutpostPlan) puts a room, once a player
 *  comes near, and it replicates to every client, which carve the same pocket around it from the seed. The generator
 *  spawns one per region and never removes them during play. A Blueprint can also stand in a level by hand, outside
 *  the plan.
 *
 *  The server spawns the modules when it begins play, each attached to a mount of its own named after its origin cell,
 *  Module_<x>_<y>_<z>, so the outpost's saved state keeps each module's under that name, and then its Inserts,
 *  each on a mount named after its face. They replicate, so clients and late joiners get them with their state.
 *
 *  Planned ones aren't saved as actors. The generator keeps their state under their region, as the world save keeps an
 *  actor's apart from its transform: the SaveGame fields of the outpost, of its components and of the actors
 *  attached to it, such as containers or switches (ARafWorldGenerator::StoreOutpostState). It brings that up to
 *  date whenever the world is saved, saves it with the world, and hands it back to the outpost it spawns for
 *  the region, right after it begins play (URafSaveSubsystem::ReadActorState). A world brings back every outpost
 *  it has spawned when it loads, so what players left inside has a floor, and always gets the generator's current
 *  class, standing where the plan puts it. The generator doesn't know one placed by hand: its Raf Save (Save)
 *  has the world save keep its state like any placed actor's.
 */
UCLASS(Abstract)
class ARafOutpost : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafOutpost();

	/** Returns the region of the outpost plan it stands in */
	const FIntVector& GetRegion() const { return Region; }

	/**
	 *  Sets the region it stands in, which also marks it as one the world generator spawned and saves. The generator
	 *  calls it on the server, before FinishSpawning.
	 */
	void SetRegion(const FIntVector& InRegion) { Region = InRegion; bPlanned = true; }

	/** Returns whether the world generator spawned it for the outpost plan, on the server */
	bool IsPlanned() const { return bPlanned; }

	/** Returns its Layout and Inserts placed on its grid. Every machine has them: they're the Blueprint's, or the level's for a copy placed by hand. */
	FRafPlacedLayout PlaceLayout() const { return FRafPlacedLayout(Layout, Inserts); }

	/** Replicates the region */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

#if WITH_EDITOR
	/** Reports what's wrong with its layout (FRafPlacedLayout), when the Blueprint is compiled or saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** Static root, at the middle of the pocket's floor, that the structure's components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;

	/** Saves a copy placed in a level by hand with the world: its state and its parts', without its transform. The generator saves the ones it spawns. */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<URafSaveComponent> Save;

	/** The modules it is built from. A module's origin cell names its saved state, so moving a module loses that. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Outpost")
	TArray<FRafOutpostModulePlacement> Layout;

	/** What stands in the openings on some faces of its grid, such as doors, panels and adapters. A face without one stays open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Outpost")
	TArray<FRafOutpostInsertPlacement> Inserts;

	/** In the editor, shows its layout: the grid view, and its modules' and inserts' meshes */
	virtual void OnConstruction(const FTransform& Transform) override;

	/**
	 *  On the server, spawns the modules and inserts its layout places, and logs what's wrong with the layout. For an
	 *  outpost the generator spawned, then has the world save leave it and what's attached to it to the generator
	 *  (URafSaveSubsystem::RegisterSavedByOther).
	 */
	virtual void BeginPlay() override;

	/** On the server, destroys its modules and inserts with it, or when its level streams out, and gives it back to the world save */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Spawns a module or insert of Class at Transform, relative to the outpost, on a new replicated mount */
	void SpawnPart(UClass* Class, FName MountName, const FTransform& Transform);

	/** The region of the outpost plan it stands in, its ID. Replicated once, for the debug views. */
	UPROPERTY(VisibleInstanceOnly, Replicated, Category="Outpost")
	FIntVector Region = FIntVector::ZeroValue;

	/** Whether the world generator spawned it for the plan (SetRegion), on the server; the world save leaves those to the generator */
	bool bPlanned = false;

	/** The modules and inserts the server spawned */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ARafOutpostPart>> Parts;

#if WITH_EDITORONLY_DATA
	/** Draws its layout on its grid in the editor */
	UPROPERTY()
	TObjectPtr<URafOutpostGridViewComponent> GridView;
#endif

#if WITH_EDITOR
	/** Adds transient copies of the static meshes of a module or insert of Class standing at Transform, relative to the outpost */
	void AddPreviewMeshes(UClass* Class, const FTransform& Transform);
#endif
};
