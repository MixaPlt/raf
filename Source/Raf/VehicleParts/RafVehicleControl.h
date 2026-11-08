#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RafVehicleControl.generated.h"

/** Interface for vehicle controls: switches now, helms and control panels later */
UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class URafVehicleControl : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Something players operate that sends values to vehicle parts. Its outputs reach parts only through the
 *  vehicle's links (URafVehiclePartsComponent::Links), which refer to it by its control ID.
 *  Controls register with their vehicle's Parts component on BeginPlay and unregister on EndPlay.
 */
class IRafVehicleControl
{
	GENERATED_BODY()

public:

	/** Returns the ID that the vehicle's links use. Must be unique within the vehicle. */
	virtual FName GetControlId() const = 0;

	/** Lists the names of the control's outputs */
	virtual void GetOutputs(TArray<FName>& OutOutputs) const = 0;

	/** Gets an output's current value. Returns false if the control has no output with that name. */
	virtual bool GetOutputValue(FName Output, float& OutValue) const = 0;
};
