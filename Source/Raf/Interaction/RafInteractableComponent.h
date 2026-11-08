#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RafInteractable.h"
#include "RafInteractableComponent.generated.h"

class URafInteractorComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafInteractedSignature, URafInteractorComponent*, Interactor);

/**
 *  Makes the component it's attached to, and everything attached under that component, interactable.
 *  Attach it to the mesh or volume players should aim at. An actor can have several, for example a
 *  vehicle's helm and hatches. To make part of a large mesh interactable, attach it to a box that
 *  uses the InteractionVolume collision preset.
 *
 *  Use it as is and bind OnInteracted (server only), or subclass it in C++ or Blueprint.
 *  It replicates, so its actor must replicate for state changes to reach clients.
 *  While a local player looks at it, its meshes render into custom depth for an outline material.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafInteractableComponent : public USceneComponent, public IRafInteractable
{
	GENERATED_BODY()

public:

	/** Called on the server when a player interacts. Change replicated state here so every machine sees the result. */
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FRafInteractedSignature OnInteracted;

	/** What interacting does, shown on the HUD as "Press 'E' to <PromptText>" */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptText;

	/** Renders the covered meshes into custom depth while a local player looks at this, so an outline material can draw them */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction|Highlight")
	bool bHighlightOnFocus = true;

	/** Custom depth stencil value written while highlighted. An outline material can use it to pick a color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction|Highlight", meta=(ClampMin="0", ClampMax="255"))
	int32 HighlightStencilValue = 1;

	/** Constructor */
	URafInteractableComponent();

	/** Returns false while players can't interact. The prompt still shows, greyed out. */
	UFUNCTION(BlueprintPure, Category="Interaction")
	bool IsInteractionEnabled() const { return bInteractionEnabled; }

	/** Lets players interact or stops them. Server only. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Interaction")
	void SetInteractionEnabled(bool bEnabled);

	//~ Begin IRafInteractable
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	virtual void BeginFocus_Implementation(URafInteractorComponent* Interactor) override;
	virtual void EndFocus_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	/** Replicates whether interaction is enabled */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Warns when nothing this interactable covers can be hit by interaction traces */
	virtual void BeginPlay() override;

	/** On a server, warns once if the actor doesn't replicate, because then clients never see this component's state change */
	void WarnIfStateCannotReplicate();

	/** False stops players from interacting. Replicated, and saved with the world when the actor has a Raf Save component. */
	UPROPERTY(EditAnywhere, Replicated, SaveGame, Category="Interaction")
	bool bInteractionEnabled = true;

private:

	/** Number of local players looking at this interactable */
	int32 LocalFocusCount = 0;

	/** True once WarnIfStateCannotReplicate has warned */
	bool bWarnedStateCannotReplicate = false;
};
