#pragma once

#include "CoreMinimal.h"
#include "RafOutpostPart.h"
#include "RafOutpostInsert.generated.h"

class URafOutpostSocketType;

/**
 *  Base class for what stands in an opening of an outpost (ARafOutpost), between two modules
 *  or in an open socket: a door, a panel that closes it, or an adapter between two kinds of opening
 *  (README.md, Inserts). Make one Blueprint per insert and put its meshes in it, modelled to its opening,
 *  with its root on the face's center and X pointing across the face. The outpost's Inserts list says where it
 *  stands.
 *
 *  The outpost spawns its inserts on the server and they replicate, so clients get them in the same places,
 *  with their state.
 */
UCLASS(Abstract)
class ARafOutpostInsert : public ARafOutpostPart
{
	GENERATED_BODY()

public:

	/** Returns the kind of opening it fits */
	URafOutpostSocketType* GetType() const { return Type; }

	/** Returns whether it joins two different kinds of opening */
	bool IsAdapter() const { return Type && OtherType && OtherType != Type; }

	/** Returns whether it fits a face whose two sides have sockets of these types; either may be null, for no socket */
	bool Fits(const URafOutpostSocketType* A, const URafOutpostSocketType* B) const;

#if WITH_EDITOR
	/** Reports an insert without a Type, when the Blueprint is saved */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

protected:

	/** The kind of opening it fits. An adapter stands with this kind on its back, X pointing away from it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TObjectPtr<URafOutpostSocketType> Type;

	/** For an adapter: the kind of opening on its front, along X. Empty means the same as Type. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Grid")
	TObjectPtr<URafOutpostSocketType> OtherType;
};
