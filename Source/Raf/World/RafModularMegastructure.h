#pragma once

#include "CoreMinimal.h"
#include "RafMegastructure.h"
#include "RafMegastructureGrid.h"
#include "RafModularMegastructure.generated.h"

class ARafMegastructureInsert;
class ARafMegastructureModule;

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
 *  A megastructure built from modules (ARafMegastructureModule). Its Layout lists them, each on a cell of the
 *  megastructure's grid (MegastructureGrid.md); a Blueprint sets it by hand until generation fills it.
 *
 *  The server spawns the modules when it begins play, each attached to a mount of its own, Module_<index>, so the
 *  megastructure's saved state keeps each module's under that name, and then its Inserts, each on a mount named after
 *  its face. They replicate, so clients and late joiners get them without knowing the layout.
 */
UCLASS(Abstract)
class ARafModularMegastructure : public ARafMegastructure
{
	GENERATED_BODY()

public:

#if WITH_EDITOR
	/** Reports modules that share a cell or leave cell (0,0,0) empty and inserts that don't fit their face, and warns of sockets that meet without connecting, when the Blueprint is saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** The modules it is built from. A module's index names its saved state, so reordering the list loses that. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructure")
	TArray<FRafMegastructureModulePlacement> Layout;

	/** What stands in the openings on some faces of its grid, such as doors, panels and adapters. A face without one stays open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructure")
	TArray<FRafMegastructureInsertPlacement> Inserts;

	/** On the server, spawns the modules and inserts */
	virtual void BeginPlay() override;

	/** On the server, destroys its modules and inserts with it */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Spawns each module of the layout on a mount of its own */
	void SpawnModules();

	/** Spawns each insert that fits its face on a mount named after the face */
	void SpawnInserts();

	/** Returns the layout's sockets in the megastructure's cells */
	TArray<FRafMegastructureSocket> GatherSockets() const;

	/** The modules the server spawned */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ARafMegastructureModule>> Modules;

	/** The inserts the server spawned */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ARafMegastructureInsert>> InsertActors;
};
