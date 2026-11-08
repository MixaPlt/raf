#pragma once

#include "CoreMinimal.h"
#include "RafVehiclePartComponent.h"
#include "RafThrusterComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafThrustChangedSignature, float, ThrustFraction);

/**
 *  Vehicle part that pushes the vehicle along its own +X axis while it's switched on and not broken.
 *
 *  Its own switch (URafPartSwitchComponent) turns it on and off. Input: Throttle (0 to 1, or -1 to 1 when it
 *  can reverse), which remote controls will drive through links; until then it reads DefaultThrottle.
 *  Thrust ramps towards the throttle over SpoolTime, on the server. ThrustFraction replicates: every machine
 *  pushes its copy of the hull with it, and shows exhaust and plays sound from it.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafThrusterComponent : public URafVehiclePartComponent
{
	GENERATED_BODY()

public:

	/** Name of the input that sets the thrust as a fraction of MaxThrust */
	static const FName InputThrottle;

	/** Called on every machine when the thrust changes: on the server as it ramps, on clients when it replicates */
	UPROPERTY(BlueprintAssignable, Category="Thruster")
	FRafThrustChangedSignature OnThrustChanged;

	/** Force at full throttle */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Thruster", meta=(ClampMin="0", Units="Newtons"))
	float MaxThrust = 10000.0f;

	/** Time to go from no thrust to full thrust, and back. 0 changes it at once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Thruster", meta=(ClampMin="0", Units="s"))
	float SpoolTime = 1.0f;

	/** Lets the throttle go down to -1, which pushes backwards */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Thruster")
	bool bCanReverse = false;

	/** Throttle while no link drives the Throttle input */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Thruster|Unlinked Inputs", meta=(ClampMin="-1", ClampMax="1"))
	float DefaultThrottle = 1.0f;

	/** Returns the current thrust as a fraction of MaxThrust, negative while pushing backwards */
	UFUNCTION(BlueprintPure, Category="Thruster")
	float GetThrustFraction() const { return ThrustFraction; }

	//~ Begin URafVehiclePartComponent
	virtual void GetInputs(FRafVehiclePartInputs& OutInputs) const override;
	virtual void UpdatePart(float DeltaTime) override;
	virtual FVector GetForce() const override;
	//~ End URafVehiclePartComponent

	/** Replicates the thrust */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** After the world save restored the thruster: also broadcasts OnThrustChanged, so the host's exhaust and sound match */
	virtual void OnRafLoaded_Implementation() override;

protected:

	/** Current thrust as a fraction of MaxThrust. Replicated, and saved with the vehicle, so a running engine doesn't spool up again after a load. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing=OnRep_ThrustFraction, SaveGame, Category="Thruster")
	float ThrustFraction = 0.0f;

	/** Passes the replicated thrust on to OnThrustChanged */
	UFUNCTION()
	void OnRep_ThrustFraction();
};
