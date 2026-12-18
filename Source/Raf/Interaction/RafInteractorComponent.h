#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafInteractable.h"
#include "RafInteractorComponent.generated.h"

class AController;
class APawn;

/** What a local player's interactor is looking at */
USTRUCT(BlueprintType)
struct FRafInteractionFocus
{
	GENERATED_BODY()

	/** The focused interactable component or actor. Null when nothing is focused. */
	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	TObjectPtr<UObject> Interactable = nullptr;

	/** Prompt to show on the HUD */
	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	FRafInteractionPrompt Prompt;

	/** False while the focused interactable can't be used, for example a locked door. The prompt shows greyed out. */
	UPROPERTY(BlueprintReadOnly, Category="Interaction")
	bool bCanInteract = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafInteractionFocusChangedSignature, const FRafInteractionFocus&, Focus);

/**
 *  Lets a pawn interact with IRafInteractable objects.
 *
 *  On the local player's machine it traces from the pawn's eyes along the camera direction every tick,
 *  keeps track of the focused interactable, and broadcasts OnFocusChanged for the HUD prompt.
 *  Interact() sends the focused interactable to the server, which checks reach and availability
 *  before calling IRafInteractable::Interact. Interactables change replicated state, and every
 *  machine reacts to it. An interactable whose InteractLocally returns true handles the press on
 *  the local player's machine instead.
 *
 *  The component replicates so it can send server RPCs. It only ticks while a local player controls the pawn.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafInteractorComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called on the local player's machine when the focused interactable, its prompt, or whether it can be used changes */
	UPROPERTY(BlueprintAssignable, Category="Interaction")
	FRafInteractionFocusChangedSignature OnFocusChanged;

	/** How far from the pawn's eyes interactables can be focused */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin="0", Units="cm"))
	float InteractionDistance = 250.0f;

	/** Radius of the focus trace. 0 traces a line; a larger radius sweeps a sphere, which makes small things easier to aim at. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin="0", Units="cm"))
	float TraceRadius = 0.0f;

	/** Trace channel that finds interactables */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction")
	TEnumAsByte<ECollisionChannel> TraceChannel = RafTraceChannel_Interaction;

	/** Extra reach the server allows on top of InteractionDistance, to absorb lag and moving vehicles */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interaction", meta=(ClampMin="0", Units="cm"))
	float ServerDistanceTolerance = 150.0f;

	/** Constructor */
	URafInteractorComponent();

	/** Updates the focus on the local player's machine */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Interacts with the focused interactable when its prompt takes Input, the pressed input. Call it on the local player's machine, for example from input. */
	UFUNCTION(BlueprintCallable, Category="Interaction")
	void Interact(ERafInteractionInput Input = ERafInteractionInput::Interact);

	/** Server only: interacts with Interactable if it's within reach and can be used. Returns true if the interaction happened. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Interaction")
	bool InteractWith(UObject* Interactable);

	/** Local player's machine: keeps the focus on Interactable whatever the player looks at, as a seat does for its occupant, until called with null */
	void SetFocusOverride(UObject* Interactable);

	/** Local player's machine: the focus trace passes through Actor, such as a held item, until RemoveIgnoredActor */
	void AddIgnoredActor(AActor* Actor);

	/** Local player's machine: the focus trace stops passing through Actor */
	void RemoveIgnoredActor(AActor* Actor);

	/** Returns what the local player is looking at */
	UFUNCTION(BlueprintPure, Category="Interaction")
	FRafInteractionFocus GetFocus() const { return Focus; }

protected:

	/** Starts following who controls the pawn */
	virtual void BeginPlay() override;

	/** Drops the focus */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Gets the focus trace: from the pawn's eyes along the camera direction. Returns false when there's nothing to trace from. */
	virtual bool GetTraceStartAndDirection(FVector& OutStart, FVector& OutDirection) const;

	/** Asks the server to interact with Interactable */
	UFUNCTION(Server, Reliable)
	void ServerInteract(UObject* Interactable);

private:

	/** Turns focus tracking on or off when the pawn's controller changes */
	UFUNCTION()
	void OnPawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	/** Returns the owner as a pawn */
	APawn* GetOwnerPawn() const;

	/** Returns true when a local player controls the owning pawn */
	bool IsLocalPlayerInteractor() const;

	/** Ticks only while a local player controls the pawn */
	void UpdateTickEnabled();

	/** Traces for an interactable and updates the focus */
	void UpdateFocus();

	/** Changes the focus, calling EndFocus and BeginFocus and broadcasting when anything changed */
	void SetFocus(UObject* NewInteractable, const FRafInteractionPrompt& NewPrompt, bool bNewCanInteract);

	/** Interactable the focus is kept on, or null */
	TWeakObjectPtr<UObject> FocusOverride;

	/** Actors the focus trace passes through */
	TArray<TWeakObjectPtr<AActor>> IgnoredActors;

	/** Current focus, on the local player's machine */
	UPROPERTY(Transient)
	FRafInteractionFocus Focus;
};
