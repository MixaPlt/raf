#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "RafAirVolumeComponent.generated.h"

class UPrimitiveComponent;

/** Object channel of air volume shapes, "AirVolume" in Config/DefaultEngine.ini. Only URafWaterSubsystem queries it. */
inline constexpr ECollisionChannel RafObjectChannel_AirVolume = ECC_GameTraceChannel2;

/**
 *  Declares air: the space inside its shapes holds air. In a level with a world generator, everything outside every
 *  air volume is water. Its shapes are the primitives attached under it with the AirVolume preset. Give one to each
 *  space that doors can close off, such as a submarine segment or a room. To find where water is, ask
 *  URafWaterSubsystem.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafAirVolumeComponent : public USceneComponent
{
	GENERATED_BODY()

public:

	/** Collision preset of its shapes */
	static const FName ShapeCollisionProfile;

	/** Constructor */
	URafAirVolumeComponent();

	/** Returns the air volume Shape belongs to: the nearest one above it in the attachment chain, or null */
	static URafAirVolumeComponent* FindVolumeOf(const USceneComponent* Shape);

	/** Returns whether it holds air at Point, a place inside its shapes. Always true until volumes can flood. */
	bool HasAirAt(const FVector& Point) const;

	/** Fills OutShapes with its shapes: the primitives attached under it, at any depth, with the AirVolume preset */
	void GetShapes(TArray<UPrimitiveComponent*>& OutShapes) const;

protected:

	/** Every machine: joins the water subsystem, and warns when it has no shape, a shape without simple collision, or a primitive without the preset */
	virtual void BeginPlay() override;

	/** Every machine: leaves the water subsystem */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Fills OutPrimitives with the primitives attached under it, at any depth, that no nearer air volume holds */
	void GetOwnPrimitives(TArray<UPrimitiveComponent*>& OutPrimitives) const;

	/** Returns whether Primitive's collision makes it a shape: the AirVolume object type, with queries on */
	static bool IsShape(const UPrimitiveComponent& Primitive);
};
