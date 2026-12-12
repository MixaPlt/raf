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

/** Whether an insert of a layout stands where it's listed, or why it's left out */
enum class ERafInsertFit : uint8
{
	Fits,
	NoClass,
	SharedFace,
	Mismatch,
};

/**
 *  A modular megastructure's Layout and Inserts placed on its grid, worked out once for spawning, the layout check and
 *  the debug view: the module that fills each cell, and the sockets and insert on each face. Entries without a class
 *  are left out, and where two modules fill one cell, or two inserts stand on one face, the first in its list wins.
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

		/** The insert standing on it, by its index in Inserts; INDEX_NONE for none */
		int32 InsertIndex = INDEX_NONE;

		/** That insert's class defaults */
		const ARafMegastructureInsert* Insert = nullptr;

		/** Returns the socket on the cell whose face Face it is, or null */
		const FRafMegastructureSocket* GetSocket(ERafGridFace Face) const;

		/** Returns whether it has a socket on both sides and they connect, through its insert if any (RafMegastructureGrid::Connect) */
		bool IsConnected() const;

		/** Returns whether its insert fits the sockets on its two sides */
		bool InsertFits() const;
	};

	/** Places Layout and Inserts on the grid */
	FRafPlacedLayout(const TArray<FRafMegastructureModulePlacement>& Layout, const TArray<FRafMegastructureInsertPlacement>& Inserts);

	/** Works out where insert Index of the Inserts it was made from stands, relative to the megastructure, unless it's left out */
	ERafInsertFit PlaceInsert(const FRafMegastructureInsertPlacement& Placement, int32 Index, FTransform& OutTransform) const;

	/** The module filling each cell, by its index in the layout */
	TMap<FIntVector, int32> ModuleByCell;

	/** Each face with a socket or an insert, by RafMegastructureGrid::GetFaceKey */
	TMap<FIntVector, FFace> Faces;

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
	/** Reports modules that share a cell or leave cell (0,0,0) empty and inserts that don't fit their face, and warns of sockets that meet without connecting, when the Blueprint is saved */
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

	/** On the server, spawns the modules and inserts */
	virtual void BeginPlay() override;

	/** On the server, destroys its modules and inserts with it, or when its level streams out */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Spawns each module of the layout on a mount of its own */
	void SpawnModules();

	/** Spawns each insert that fits its face on a mount named after the face */
	void SpawnInserts();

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
