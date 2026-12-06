#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafMegastructureGrid.h"
#include "RafMegastructureModule.generated.h"

class USceneComponent;

/**
 *  Base class for the modules a modular megastructure is built from (ARafModularMegastructure). Make one Blueprint
 *  per module and put its meshes, its collision and its own Raf Air Volume in it; without one, the module is full of
 *  water. Its Footprint and Sockets say how it sits on the megastructure's grid (MegastructureGrid.md): model it with
 *  its root on the origin cell's floor center and its hull inside its cells.
 *
 *  The megastructure spawns its modules on the server and they replicate, so clients get them in the same places,
 *  with their state.
 */
UCLASS(Abstract)
class ARafMegastructureModule : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafMegastructureModule();

	/** Returns the cells it occupies, relative to its origin cell */
	const TArray<FIntVector>& GetFootprint() const { return Footprint; }

	/** Returns its connection points */
	const TArray<FRafMegastructureSocket>& GetSockets() const { return Sockets; }

#if WITH_EDITOR
	/** Reports a footprint or socket that doesn't fit the grid's rules, when the Blueprint is saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** The grid cells it occupies, relative to its origin cell (0,0,0), which must be one of them */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TArray<FIntVector> Footprint = { FIntVector::ZeroValue };

	/** Its connection points: the openings in its hull, each on an outer face of one of its cells */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TArray<FRafMegastructureSocket> Sockets;

	/** Movable root, at the module's origin, that its components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;
};
