#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehicleTestMotionComponent.generated.h"

/**
 *  Debug driver for testing vehicles without driving controls.
 *  Pushes the owner's simulated root body back and forth while swinging its yaw, and can turn gravity on after a
 *  delay. Both run only where the owner has authority. Staying upright is URafVehicleUprightComponent.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafVehicleTestMotionComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Turns the back-and-forth and yaw motion on or off */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion")
	bool bMotionEnabled = true;

	/** Peak acceleration along the vehicle's forward axis, in cm/s² */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(ClampMin="0"))
	float ForwardAcceleration = 250.0f;

	/** Peak yaw acceleration, in degrees/s² */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(ClampMin="0"))
	float YawAcceleration = 15.0f;

	/** Duration of one full forward/back and left/right cycle */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(ClampMin="0.1", Units="s"))
	float Period = 8.0f;

	/** Turns gravity on for the vehicle this long after play starts, to test falling. Negative means never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(Units="s"))
	float EnableGravityAfter = -1.0f;

	/** Constructor */
	URafVehicleTestMotionComponent();

	/** Authority: applies the drift and turns gravity on */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:

	/** Time since the motion started */
	float ElapsedTime = 0.0f;

	/** True once EnableGravityAfter has fired */
	bool bGravityEnabled = false;
};
