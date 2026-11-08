#pragma once

#include "CoreMinimal.h"
#include "RafInteractableComponent.h"
#include "RafPartSwitchComponent.generated.h"

class URafVehiclePartComponent;

/**
 *  On/off switch built into a vehicle part. Players flip it with Interact, and it switches the nearest part
 *  above it on or off directly, without going through the vehicle. The part holds the state, so the prompt
 *  always matches it on every machine.
 *
 *  Attach it under the part, or under one of the part's meshes: an interactable covers the component it's
 *  attached to and everything under that component, so players aim at the part itself.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafPartSwitchComponent : public URafInteractableComponent
{
	GENERATED_BODY()

public:

	/** Prompt while the part is on, for example "stop engine". When empty, PromptText is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptWhenOn;

	/** Prompt while the part is off, for example "start engine". When empty, PromptText is used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	FText PromptWhenOff;

	/** Constructor */
	URafPartSwitchComponent();

	/** Returns the part this switch turns on and off: the nearest part above it in its actor, or null */
	UFUNCTION(BlueprintPure, Category="Interaction")
	URafVehiclePartComponent* GetPart() const;

	//~ Begin IRafInteractable
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

protected:

	/** Warns when there's no part above the switch */
	virtual void BeginPlay() override;
};
