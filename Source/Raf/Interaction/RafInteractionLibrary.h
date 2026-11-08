#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RafInteractionLibrary.generated.h"

class UPrimitiveComponent;

/**
 *  Maps trace hits to interactables and back.
 *
 *  Coverage rule: an interactable component covers the component it's attached to and everything
 *  attached under that component. When several cover a hit, the one attached closest to it wins.
 *  A primitive component or an actor that implements IRafInteractable itself works too.
 */
UCLASS()
class URafInteractionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:

	/** Returns true if Object implements IRafInteractable, in C++ or in Blueprint */
	UFUNCTION(BlueprintPure, Category="Interaction")
	static bool IsInteractable(const UObject* Object);

	/**
	 *  Returns the interactable that a trace hit on HitComponent focuses, or null. In order:
	 *  1. HitComponent itself, if it's interactable.
	 *  2. Walking up the attachment chain from HitComponent without leaving its actor, the first
	 *     interactable attached directly to the current level.
	 *  3. An interactable that is the actor's root component.
	 *  4. The actor, if it's interactable.
	 */
	UFUNCTION(BlueprintPure, Category="Interaction")
	static UObject* FindInteractable(UPrimitiveComponent* HitComponent);

	/** Returns the primitives of the interactable's actor whose hits focus that interactable */
	UFUNCTION(BlueprintCallable, Category="Interaction")
	static void GetCoveredPrimitives(UObject* Interactable, TArray<UPrimitiveComponent*>& OutPrimitives);

	/** Returns the distance from Point to the nearest bounds of the interactable's covered primitives, or to its location if it covers none */
	static double GetDistanceToInteractable(UObject* Interactable, const FVector& Point);

	/** Turns custom depth rendering on or off for the interactable's covered meshes, so an outline post-process material can draw them */
	UFUNCTION(BlueprintCallable, Category="Interaction")
	static void SetHighlighted(UObject* Interactable, bool bHighlighted, int32 StencilValue = 1);
};
