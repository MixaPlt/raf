#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafMegastructureInsert.generated.h"

class URafMegastructureSocketType;
class USceneComponent;

/**
 *  Base class for what stands in an opening of a modular megastructure (ARafModularMegastructure), between two modules
 *  or in an open socket: a door, a panel that closes it, or an adapter between two kinds of opening
 *  (MegastructureGrid.md, Inserts). Make one Blueprint per insert and put its meshes in it, modelled to its opening,
 *  with its root on the face's center and X pointing across the face. The megastructure's Inserts list says where it
 *  stands.
 *
 *  The megastructure spawns its inserts on the server and they replicate, so clients get them in the same places,
 *  with their state.
 */
UCLASS(Abstract)
class ARafMegastructureInsert : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafMegastructureInsert();

	/** Returns the kind of opening it fits */
	URafMegastructureSocketType* GetType() const { return Type; }

	/** Returns whether it joins two different kinds of opening */
	bool IsAdapter() const { return Type && OtherType && OtherType != Type; }

	/** Returns whether it fits a face whose two sides have sockets of these types; either may be null, for no socket */
	bool Fits(const URafMegastructureSocketType* A, const URafMegastructureSocketType* B) const;

#if WITH_EDITOR
	/** Reports an insert without a Type, when the Blueprint is saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** The kind of opening it fits. An adapter stands with this kind on its back, X pointing away from it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TObjectPtr<URafMegastructureSocketType> Type;

	/** For an adapter: the kind of opening on its front, along X. Empty means the same as Type. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TObjectPtr<URafMegastructureSocketType> OtherType;

	/** Movable root, on the face's center, that its components attach to */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> Root;
};
