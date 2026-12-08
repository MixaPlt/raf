#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafToggleMoverComponent.generated.h"

class URafToggleInteractableComponent;

/** One component a Raf Toggle Mover moves, with its places relative to its parent */
USTRUCT()
struct FRafToggleMoverPart
{
	GENERATED_BODY()

	/** Name of the component to move: one of the actor's scene components, such as Door */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FName Component;

	/** Location relative to its parent while closed, the toggle off */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FVector ClosedLocation = FVector::ZeroVector;

	/** Rotation relative to its parent while closed */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FRotator ClosedRotation = FRotator::ZeroRotator;

	/** Location relative to its parent while open, the toggle on */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FVector OpenLocation = FVector::ZeroVector;

	/** Rotation relative to its parent while open. It turns through the angles between, not the shortest way: yaw 0 to 270 swings 270 degrees. */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FRotator OpenRotation = FRotator::ZeroRotator;
};

/**
 *  Moves parts of its actor, such as a door or a door's leaves, between closed and open places, following a Raf Toggle
 *  Interactable. Every machine moves its own copy from the toggle's replicated state, so nothing in it replicates or
 *  is saved. It jumps to the state at BeginPlay and after a load, and eases between the two over MoveTime when the
 *  state changes. It ticks only while moving, so it works on actors that can't tick, such as megastructure modules.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafToggleMoverComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Name of the toggle it follows. Empty: the actor's only Raf Toggle Interactable. */
	UPROPERTY(EditAnywhere, Category="Interaction")
	FName ToggleName;

	/** Time to go from closed to open, or back. 0 jumps. */
	UPROPERTY(EditAnywhere, Category="Interaction", meta=(Units="s", ClampMin="0"))
	float MoveTime = 0.6f;

	/** The components it moves, with their closed and open places */
	UPROPERTY(EditAnywhere, Category="Interaction")
	TArray<FRafToggleMoverPart> Parts;

	/** Constructor */
	URafToggleMoverComponent();

	/** Puts the parts where the toggle's state says. Call it from OnConstruction to show the state in the editor. */
	void SnapToState();

	/** Moves the parts toward the toggle's state, and stops ticking once they're there */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:

	/** Starts following the toggle, from its current state */
	virtual void BeginPlay() override;

private:

	/** Returns the toggle it follows, or null */
	URafToggleInteractableComponent* FindToggle() const;

	/** Puts the parts at Progress, eased */
	void MoveParts();

	/** Starts moving to the new state, or jumps there */
	UFUNCTION()
	void HandleToggled(bool bIsOn);

	/** The toggle it follows, found at BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<URafToggleInteractableComponent> Toggle;

	/** Where the parts are: 0 closed, 1 open */
	float Progress = 0.0f;

	/** Engine frame in which it began play */
	uint64 BeginPlayFrame = 0;
};
