#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehiclePassengerComponent.generated.h"

class ARafVehicle;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRafVehicleChangedSignature, ARafVehicle*, NewVehicle, ARafVehicle*, OldVehicle);

/**
 *  Tells gameplay which ARafVehicle the character rides: the one its movement base is part of, such as a deck or an
 *  attachment it stands on, or the one a crewmate it stands on rides. A rider stays aboard while jumping or falling
 *  above the vehicle, and standing next to the hull doesn't count.
 *
 *  It only reports. URafCharacterMovementComponent makes riders move with the vehicle, so characters need it to ride
 *  (ARafCharacter has both). Every machine works riding out for itself from the replicated movement base.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafVehiclePassengerComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called on every machine when the character starts riding a vehicle, moves to another one, or stops riding (NewVehicle is null). Fires at the end of the frame it happened in. */
	UPROPERTY(BlueprintAssignable, Category="Vehicle")
	FRafVehicleChangedSignature OnVehicleChanged;

	/** Constructor */
	URafVehiclePassengerComponent();

	/** Returns the vehicle the character rides, or null */
	UFUNCTION(BlueprintPure, Category="Vehicle")
	ARafVehicle* GetVehicle() const;

	/** Reports a change of vehicle through OnVehicleChanged and the log */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:

	/** Vehicle last reported through OnVehicleChanged */
	TWeakObjectPtr<ARafVehicle> ReportedVehicle;

	/** True while a vehicle is reported, so leaving one that's gone is still reported */
	bool bReportedRiding = false;
};
