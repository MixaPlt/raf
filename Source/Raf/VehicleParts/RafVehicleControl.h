#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RafVehicleControl.generated.h"

/** Interface for remote vehicle controls, such as helms and control panels. A part's own switch doesn't use it. */
UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class URafVehicleControl : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Something players operate that sends values to vehicle parts. Its outputs reach parts only through the
 *  vehicle's links (URafVehiclePartsComponent::Links), which refer to it by its control ID.
 *  Controls don't register: the vehicle's Parts component finds them on the vehicle and on the actors attached
 *  to it, with the parts (URafVehiclePartsComponent::MarkPartsDirty).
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
