#pragma once

#include "CoreMinimal.h"
#include "RafOutpostGrid.h"
#include "RafOutpostPart.h"
#include "RafOutpostModule.generated.h"

class URafOutpostGridViewComponent;

/**
 *  Base class for the modules an outpost is built from (ARafOutpost). Make one Blueprint
 *  per module and put its meshes, its collision and its own Raf Air Volume in it; without one, the module is full of
 *  water. Its Footprint and Sockets say how it sits on the outpost's grid (README.md): model it with
 *  its root on the origin cell's floor center and its hull inside its cells.
 *
 *  The outpost spawns its modules on the server and they replicate, so clients get them in the same places,
 *  with their state.
 */
UCLASS(Abstract)
class ARafOutpostModule : public ARafOutpostPart
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafOutpostModule();

	/** Returns the cells it occupies, relative to its origin cell */
	const TArray<FIntVector>& GetFootprint() const { return Footprint; }

	/** Returns its connection points */
	const TArray<FRafOutpostSocket>& GetSockets() const { return Sockets; }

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
	TArray<FRafOutpostSocket> Sockets;

	/** In the editor, redraws its grid view, since its Footprint or Sockets may have changed */
	virtual void OnConstruction(const FTransform& Transform) override;

#if WITH_EDITORONLY_DATA
	/** Draws its cells and sockets in its Blueprint's viewport */
	UPROPERTY()
	TObjectPtr<URafOutpostGridViewComponent> GridView;
#endif
};
