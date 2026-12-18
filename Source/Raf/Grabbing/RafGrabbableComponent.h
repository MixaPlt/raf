#pragma once

#include "CoreMinimal.h"
#include "RafInteractableComponent.h"
#include "RafGrabbableComponent.generated.h"

class APawn;
class UPrimitiveComponent;

/**
 *  Lets players grab what it's attached to, a primitive that simulates physics, such as ARafPhysicsProp's mesh.
 *  Grab (G by default) makes the player's pawn hold it, and the pawn's URafGrabberComponent pulls it in front of the eyes.
 *
 *  Holder replicates, and every machine works out the rest from it. The holder's machine simulates its own copy, and
 *  every other machine follows the server's.
 *  The actor must replicate, with its movement.
 */
UCLASS(ClassGroup=(Raf), Blueprintable, meta=(BlueprintSpawnableComponent))
class URafGrabbableComponent : public URafInteractableComponent
{
	GENERATED_BODY()

public:

	/** Constructor */
	URafGrabbableComponent();

	/** Returns the pawn holding this, or null */
	UFUNCTION(BlueprintPure, Category="Grabbing")
	APawn* GetHolder() const { return Holder; }

	/** Returns the primitive this is attached to, which the holder pulls, or null */
	UPrimitiveComponent* GetBody() const;

	/** Server only: makes NewHolder hold this, or lets go with null */
	void SetHolder(APawn* NewHolder);

	//~ Begin IRafInteractable
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	/** Replicates the holder */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Keeps the server's physics state off the holder's copy, and takes up a holder that arrived first */
	virtual void BeginPlay() override;

	/** The holder lets go of an item that's gone */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** The pawn holding this, or null. The server sets it; every machine works out the hold from it. */
	UPROPERTY(ReplicatedUsing=OnRep_Holder)
	TObjectPtr<APawn> Holder;

	/** Passes the replicated holder on to the grabbers */
	UFUNCTION()
	void OnRep_Holder(APawn* OldHolder);

private:

	/** Every machine: tells the old holder's grabber it let go and the new one's that it holds this */
	void HolderChanged(APawn* OldHolder);
};
