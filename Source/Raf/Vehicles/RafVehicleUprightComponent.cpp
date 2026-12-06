#include "RafVehicleUprightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

URafVehicleUprightComponent::URafVehicleUprightComponent()
{
	// apply the torque before the physics step that uses it
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void URafVehicleUprightComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const AActor* const Owner = GetOwner();
	UPrimitiveComponent* const Body = Owner ? Cast<UPrimitiveComponent>(Owner->GetRootComponent()) : nullptr;
	if (!Body || !Body->IsSimulatingPhysics() || Strength <= 0.0f)
	{
		return;
	}

	FVector Axis;
	double Angle;
	FQuat::FindBetweenNormals(Body->GetUpVector(), FVector::UpVector).ToAxisAndAngle(Axis, Angle);
	Body->AddTorqueInRadians(Axis * Angle * Strength, NAME_None, true);
}
