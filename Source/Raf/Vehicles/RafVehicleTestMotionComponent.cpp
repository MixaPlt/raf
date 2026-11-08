#include "RafVehicleTestMotionComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

URafVehicleTestMotionComponent::URafVehicleTestMotionComponent()
{
	// apply forces before the physics step that uses them
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void URafVehicleTestMotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	AActor* Owner = GetOwner();
	UPrimitiveComponent* Body = Owner ? Cast<UPrimitiveComponent>(Owner->GetRootComponent()) : nullptr;

	if (!Body || !Body->IsSimulatingPhysics())
	{
		return;
	}

	// the righting depends only on the current rotation, so every machine applies it and clients' hulls turn
	// upright as the server's does instead of waiting for corrections
	if (UprightStrength > 0.0f)
	{
		FVector Axis;
		double Angle;
		FQuat::FindBetweenNormals(Body->GetUpVector(), FVector::UpVector).ToAxisAndAngle(Axis, Angle);
		Body->AddTorqueInRadians(Axis * Angle * UprightStrength, NAME_None, true);
	}

	// the drift and delayed gravity follow the time since play started, which differs between machines, so only
	// the server runs them and clients follow through replicated movement
	if (!Owner->HasAuthority())
	{
		return;
	}

	ElapsedTime += DeltaTime;

	if (EnableGravityAfter >= 0.0f && !bGravityEnabled && ElapsedTime >= EnableGravityAfter)
	{
		Body->SetEnableGravity(true);
		bGravityEnabled = true;
	}

	// accelerations rather than forces, so the vehicle's mass doesn't matter
	if (bMotionEnabled)
	{
		const float Phase = UE_TWO_PI * ElapsedTime / FMath::Max(Period, 0.1f);
		Body->AddForce(Body->GetForwardVector() * ForwardAcceleration * FMath::Sin(Phase), NAME_None, true);
		Body->AddTorqueInDegrees(FVector::UpVector * YawAcceleration * FMath::Cos(Phase), NAME_None, true);
	}
}
