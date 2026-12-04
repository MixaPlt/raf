#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafCameraZoomComponent.generated.h"

class USpringArmComponent;

/**
 *  Moves the owner's camera boom closer or farther, a step at a time, and glides it there. Cosmetic: it runs on the
 *  local player's machine only and nothing replicates. It ticks only while the camera moves.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafCameraZoomComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	URafCameraZoomComponent();

	/** Closest the camera gets to the character */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Zoom", meta=(Units="cm", ClampMin="0"))
	float MinDistance = 150.f;

	/** Farthest the camera gets from the character */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Zoom", meta=(Units="cm", ClampMin="0"))
	float MaxDistance = 800.f;

	/** How far one zoom step (a mouse wheel notch) moves the camera */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Zoom", meta=(Units="cm", ClampMin="0"))
	float StepDistance = 50.f;

	/** How smoothly the camera glides to its new distance: it covers most of the way in twice this time. 0 snaps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera Zoom", meta=(Units="Seconds", ClampMin="0"))
	float SmoothingTime = 0.1f;

	/** Moves the camera Steps zoom steps closer; negative moves it away */
	UFUNCTION(BlueprintCallable, Category="Camera Zoom")
	void Zoom(float Steps);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:

	virtual void BeginPlay() override;

private:

	/** The owner's spring arm, found at BeginPlay */
	UPROPERTY(Transient)
	TObjectPtr<USpringArmComponent> CameraBoom;

	/** Boom length the camera glides to */
	float TargetDistance = 0.f;
};
