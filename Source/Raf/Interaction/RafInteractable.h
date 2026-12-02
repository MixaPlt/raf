#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "UObject/Interface.h"
#include "RafInteractable.generated.h"

class URafInteractorComponent;

/** Trace channel that finds interactables. It's named "Interaction" in DefaultEngine.ini and responds like Visibility. */
inline constexpr ECollisionChannel RafTraceChannel_Interaction = ECC_GameTraceChannel1;

/** What the HUD prompt shows for an interactable */
USTRUCT(BlueprintType)
struct FRafInteractionPrompt
{
	GENERATED_BODY()

	/** What interacting does, for example "open door". The HUD shows it as "Press 'E' to open door". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText ActionText;

	/** Returns true when both prompts display the same text */
	bool IsSameAs(const FRafInteractionPrompt& Other) const
	{
		return ActionText.ToString().Equals(Other.ActionText.ToString(), ESearchCase::CaseSensitive);
	}
};

UINTERFACE(MinimalAPI, Blueprintable)
class URafInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Something players can interact with, such as a door, a lever or an item.
 *  URafInteractableComponent and its subclasses implement it and can sit on any actor; actors and
 *  primitive components can implement it directly. URafInteractionLibrary::FindInteractable decides
 *  which interactable a trace hit belongs to.
 *
 *  Where each function runs:
 *  - CanInteract: on the local player's machine to grey out the prompt, and on the server before Interact.
 *    Read only replicated state so both agree. The generated default returns false, so override it.
 *  - GetInteractionPrompt: on the local player's machine. An empty prompt hides the interactable.
 *  - InteractLocally: on the local player's machine when the player presses Interact. Returning true handles the
 *    press there, and nothing goes to the server's Interact. The generated default returns false.
 *  - Interact: on the server only. Change replicated state here; every machine reacts to it.
 *  - BeginFocus / EndFocus: on the local player's machine. Cosmetic only, for example a highlight.
 *
 *  Blueprint classes can implement this interface too, so call it through the Execute_ functions and
 *  check Implements<URafInteractable>() instead of casting.
 */
class IRafInteractable
{
	GENERATED_BODY()

public:

	/** Returns true when Interactor can interact right now. Read only replicated state. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	bool CanInteract(URafInteractorComponent* Interactor) const;

	/** Returns the prompt shown on the HUD while a local player looks at this interactable. An empty one hides it: no prompt, no outline, no interaction. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	FRafInteractionPrompt GetInteractionPrompt(URafInteractorComponent* Interactor) const;

	/** Called on the local player's machine when the player presses Interact on this. Return true to handle the press here instead of on the server, as a ladder does: getting on is part of the character's predicted movement. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	bool InteractLocally(URafInteractorComponent* Interactor);

	/** Performs the interaction. Called on the server only. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void Interact(URafInteractorComponent* Interactor);

	/** A local player started looking at this interactable */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void BeginFocus(URafInteractorComponent* Interactor);

	/** A local player stopped looking at this interactable */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="Interaction")
	void EndFocus(URafInteractorComponent* Interactor);
};
