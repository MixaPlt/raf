#pragma once

#include "CoreMinimal.h"
#include "RafInteractableComponent.h"
#include "RafSaveable.h"
#include "RafToggleInteractableComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafToggledSignature, bool, bIsOn);

/**
 *  Interactable with an on/off state that each interaction flips, for doors, hatches, levers and lights.
 *  The state replicates; bind OnToggled to show it on every machine. OnToggled fires only when the state
 *  changes, so effects read IsOn at BeginPlay for the starting state: no event comes for it. It's saved with
 *  the world when the actor has a Raf Save component, and OnToggled fires on the host after a load, as it does
 *  on clients.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafToggleInteractableComponent : public URafInteractableComponent, public IRafSaveable
{
	GENERATED_BODY()

public:

	/** Called on every machine when the state changes: on the server when it's set, on clients when it replicates */
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FRafToggledSignature OnToggled;

	/** Prompt while on, for example "close door". When empty, PromptText is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptWhenOn;

	/** Prompt while off, for example "open door". When empty, PromptText is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptWhenOff;

	/** Constructor */
	URafToggleInteractableComponent();

	/** Returns the current state */
	UFUNCTION(BlueprintPure, Category="Interaction")
	bool IsOn() const { return bIsOn; }

	/** Sets the state. Server only; called from a constructor, it sets the starting state. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Interaction")
	void SetIsOn(bool bNewIsOn);

	//~ Begin IRafInteractable
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	/** Replicates the state */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** After the world save restored the state: broadcasts OnToggled, so the host shows it as clients do */
	virtual void OnRafLoaded_Implementation() override;

protected:

	/** Warns if the actor doesn't replicate, since clients would never see the state change */
	virtual void BeginPlay() override;

	/** Current state. Set the starting state here. Saved with the world when the actor has a Raf Save component. */
	UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_IsOn, SaveGame, Category="Interaction")
	bool bIsOn = false;

	/** Passes the replicated state on to OnToggled */
	UFUNCTION()
	void OnRep_IsOn();
};
