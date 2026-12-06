#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafVehicleAttachment.generated.h"

class ARafVehicle;

/**
 *  Base class for vehicle attachments: engines and thrusters now, fins and turrets later. Make one Blueprint
 *  per attachment type and put its parts (URafVehiclePartComponent), meshes and switches in it.
 *
 *  Mount it on a vehicle with a Child Actor component under the vehicle's hull, with Set Owner ticked. The
 *  server spawns the attachment there and it replicates, so clients get it on the same mount. The vehicle's
 *  Parts component finds the attachment's parts through the attachment and applies their forces to the hull.
 *
 *  Attachments aren't welded into the vehicle's body yet: they add no shape or mass, so they must not have
 *  physics collision.
 */
UCLASS(Abstract)
class ARafVehicleAttachment : public AActor
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafVehicleAttachment();

	/** Returns the vehicle this attachment is mounted on: the actor at the root of its attachment, or null */
	UFUNCTION(BlueprintPure, Category="Vehicle Attachment")
	ARafVehicle* GetVehicle() const;

	/** Keeps the attachment, which moves with its vehicle, out of the navmesh */
	virtual void OnConstruction(const FTransform& Transform) override;

	/** Clients: tells the vehicle it left and the one it joined to find their parts again */
	virtual void OnRep_AttachmentReplication() override;

protected:

	/** Turns off overlap events, as the vehicle does, and warns about physics collision, which would push the vehicle while attachments aren't welded */
	virtual void BeginPlay() override;
};
