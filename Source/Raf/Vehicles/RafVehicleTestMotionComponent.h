#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehicleTestMotionComponent.generated.h"

/**
 *  Debug driver for testing vehicles without driving controls.
 *  Pushes the owner's simulated root body back and forth while swinging its yaw.
 *  The self-righting runs on every machine, so clients' hulls turn upright as the server's does; the drift and
 *  delayed gravity run only where the owner has authority.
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

	/** Strength of a torque that tips the vehicle back upright, like buoyancy would. 0 turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(ClampMin="0"))
	float UprightStrength = 0.0f;

	/** Turns gravity on for the vehicle this long after play starts, to test falling. Negative means never. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Test Motion", meta=(Units="s"))
	float EnableGravityAfter = -1.0f;

	/** Constructor */
	URafVehicleTestMotionComponent();

	/** Every machine: applies the self-righting. Authority: applies the drift and turns gravity on. */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:

	/** Time since the motion started */
	float ElapsedTime = 0.0f;

	/** True once EnableGravityAfter has fired */
	bool bGravityEnabled = false;
};
