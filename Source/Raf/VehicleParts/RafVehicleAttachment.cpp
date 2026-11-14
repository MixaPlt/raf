#include "RafVehicleAttachment.h"
#include "RafVehicle.h"
#include "Components/PrimitiveComponent.h"
#include "Raf.h"

ARafVehicleAttachment::ARafVehicleAttachment()
{
	PrimaryActorTick.bCanEverTick = false;

	// replicates so clients get the attachment and its parts' state. It follows its mount through attachment
	// replication, so its own movement doesn't replicate
	bReplicates = true;
	SetReplicatingMovement(false);
}

ARafVehicle* ARafVehicleAttachment::GetVehicle() const
{
	const USceneComponent* const Root = GetRootComponent();
	return Root ? Cast<ARafVehicle>(Root->GetAttachmentRootActor()) : nullptr;
}

void ARafVehicleAttachment::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// it moves with its vehicle, so none of its components may be baked into the navmesh, as on the vehicle itself
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetCanEverAffectNavigation(false);
	}
}

void ARafVehicleAttachment::BeginPlay()
{
	Super::BeginPlay();

	// without welding, physics collision here would be a separate body that moves with the vehicle and pushes against it
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		if (CollisionEnabledHasPhysics(Primitive->GetCollisionEnabled()))
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle attachment '%s': component '%s' has physics collision. Attachments aren't welded into the vehicle yet, so it would push the vehicle. Use the VehiclePassenger preset or NoCollision."),
				*GetName(), *Primitive->GetName());
		}
	}
}
