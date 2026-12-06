#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehicleUprightComponent.generated.h"

/**
 *  Tips the owner's simulated root body back upright, like buoyancy would. Runs on every machine: the torque depends
 *  only on the current rotation, so clients' hulls turn upright as the server's does.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafVehicleUprightComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Strength of the torque that tips the vehicle back upright, as angular acceleration per radian of tilt. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Upright", meta=(ClampMin="0"))
	float Strength = 2.0f;

	/** Constructor */
	URafVehicleUprightComponent();

	/** Every machine: applies the righting torque */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};
