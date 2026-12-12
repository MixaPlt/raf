#pragma once

#include "CoreMinimal.h"
#include "RafMegastructure.h"
#include "RafMegastructureGrid.h"
#include "RafModularMegastructure.generated.h"

class ARafMegastructureInsert;
class ARafMegastructureModule;
class ARafMegastructurePart;
class URafMegastructureGridViewComponent;

/** One module of a modular megastructure's layout: which module, and where it stands on the megastructure's grid */
USTRUCT(BlueprintType)
struct FRafMegastructureModulePlacement
{
	GENERATED_BODY()

	/** The module to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	TSubclassOf<ARafMegastructureModule> ModuleClass;

	/** The grid cell the module's origin cell goes on. Cell (0,0,0) is on the megastructure's origin. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	FIntVector Cell = FIntVector::ZeroValue;

	/** How many quarter turns of yaw the module is turned, about its origin cell */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module", meta=(ClampMin="0", ClampMax="3"))
	int32 Turns = 0;
};

/** One insert of a modular megastructure: what stands in the opening on one face of its grid, such as a door */
USTRUCT(BlueprintType)
struct FRafMegastructureInsertPlacement
{
	GENERATED_BODY()

	/** The insert to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	TSubclassOf<ARafMegastructureInsert> InsertClass;

	/** A grid cell on either side of the face */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	FIntVector Cell = FIntVector::ZeroValue;

	/** The face of that cell the insert stands on. On a wall, the insert's X points away from the cell, except an adapter's, which points away from its Type. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Insert")
	ERafGridFace Face = ERafGridFace::PosX;
};

/**
 *  A modular megastructure's Layout and Inserts placed on its grid, worked out once for spawning, the editor's preview,
 *  the layout check and the debug views: the module that fills each cell, the sockets and insert on each face, the
 *  modules and inserts to spawn, and what's wrong with the layout.
 *
 *  Left out: a module or insert without a class, a module with its origin on an earlier module's, since a mount is
 *  named after that cell, an insert on a face an earlier insert is listed on, and an insert that doesn't fit its face's
 *  sockets. Modules that share another cell both stand, and the cell counts as the first one's.
 */
struct FRafPlacedLayout
{
	/** A module's socket in the megastructure's cells */
	struct FSocket
	{
		/** The socket, moved and turned with its module */
		FRafMegastructureSocket Socket;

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
		const ARafMegastructureInsert* Insert = nullptr;

		/** Returns the socket on the cell whose face Face it is, or null */
		const FRafMegastructureSocket* GetSocket(ERafGridFace Face) const;

		/** Returns whether it has a socket on both sides and they connect, through its insert if any (RafMegastructureGrid::Connect) */
		bool IsConnected() const;
	};

	/** A module or insert to spawn */
	struct FPart
	{
		/** Its class */
		UClass* Class = nullptr;

		/** The name of the mount it stands on, which names its saved state */
		FName MountName;

		/** Where it stands, relative to the megastructure */
		FTransform Transform;
	};

	/** Places Layout and Inserts on the grid */
	FRafPlacedLayout(const TArray<FRafMegastructureModulePlacement>& Layout, const TArray<FRafMegastructureInsertPlacement>& Inserts);

	/** The module filling each cell, by its index in the layout */
	TMap<FIntVector, int32> ModuleByCell;

	/** Each face with a socket or an insert listed on it, by RafMegastructureGrid::GetFaceKey */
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
 *  A megastructure built from modules (ARafMegastructureModule). Its Layout lists them, each on a cell of the
 *  megastructure's grid (README.md); a Blueprint sets it by hand until generation fills it.
 *
 *  The server spawns the modules when it begins play, each attached to a mount of its own named after its origin cell,
 *  Module_<x>_<y>_<z>, so the megastructure's saved state keeps each module's under that name, and then its Inserts,
 *  each on a mount named after its face. They replicate, so clients and late joiners get them with their state.
 */
UCLASS(Abstract)
class ARafModularMegastructure : public ARafMegastructure
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafModularMegastructure();

	/** Returns its Layout and Inserts placed on its grid. Every machine has them: they're the Blueprint's, or the level's for a copy placed by hand. */
	FRafPlacedLayout PlaceLayout() const { return FRafPlacedLayout(Layout, Inserts); }

#if WITH_EDITOR
	/** Reports what's wrong with its layout (FRafPlacedLayout), when the Blueprint is compiled or saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** The modules it is built from. A module's origin cell names its saved state, so moving a module loses that. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructure")
	TArray<FRafMegastructureModulePlacement> Layout;

	/** What stands in the openings on some faces of its grid, such as doors, panels and adapters. A face without one stays open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructure")
	TArray<FRafMegastructureInsertPlacement> Inserts;

	/** In the editor, shows its layout: the grid view, and its modules' and inserts' meshes */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** On the server, spawns the modules and inserts its layout places, and logs what's wrong with the layout */
	virtual void BeginPlay() override;

	/** On the server, destroys its modules and inserts with it, or when its level streams out */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Spawns a module or insert of Class at Transform, relative to the megastructure, on a new replicated mount */
	void SpawnPart(UClass* Class, FName MountName, const FTransform& Transform);

	/** The modules and inserts the server spawned */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ARafMegastructurePart>> Parts;

#if WITH_EDITORONLY_DATA
	/** Draws its layout on its grid in the editor */
	UPROPERTY()
	TObjectPtr<URafMegastructureGridViewComponent> GridView;
#endif

#if WITH_EDITOR
	/** Adds transient copies of the static meshes of a module or insert of Class standing at Transform, relative to the megastructure */
	void AddPreviewMeshes(UClass* Class, const FTransform& Transform);
#endif
};
