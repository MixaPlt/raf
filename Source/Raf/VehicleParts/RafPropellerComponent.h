#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "RafPropellerComponent.generated.h"

class URafThrusterComponent;

/**
 *  Propeller mesh that spins with the thruster above it: about its own X axis, at MaxSpeed times the thrust
 *  fraction, and backwards while the thruster reverses. Positive thrust turns it so +Z moves towards -Y.
 *
 *  Cosmetic only: every machine with a screen reads the replicated thrust each frame, so the host, clients and
 *  late joiners see it spin, and nothing about it replicates. Attach it under a URafThrusterComponent (or under
 *  one of its meshes), with the propeller's axis on the mesh's X axis through its origin.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafPropellerComponent : public UStaticMeshComponent
{
	GENERATED_BODY()

public:

	/** Spin speed at full thrust */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Propeller", meta=(ClampMin="0", Units="RevolutionsPerMinute"))
	float MaxSpeed = 150.0f;

	/** Constructor */
	URafPropellerComponent();

	/** Returns the thruster that drives this propeller: the nearest one above it in its actor, or null */
	UFUNCTION(BlueprintPure, Category="Propeller")
	URafThrusterComponent* GetThruster() const;

	/** Turns the propeller by this frame's share of its speed */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:

	/** Finds the thruster, and stops ticking where there's nothing to show */
	virtual void BeginPlay() override;

private:

	/** The thruster found at BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<URafThrusterComponent> Thruster;
};
