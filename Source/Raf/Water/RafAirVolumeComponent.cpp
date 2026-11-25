#include "RafAirVolumeComponent.h"
#include "RafWaterSubsystem.h"
#include "Raf.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "PhysicsEngine/BodySetup.h"

const FName URafAirVolumeComponent::ShapeCollisionProfile(TEXT("AirVolume"));

URafAirVolumeComponent::URafAirVolumeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

URafAirVolumeComponent* URafAirVolumeComponent::FindVolumeOf(const USceneComponent* Shape)
{
	for (USceneComponent* Parent = Shape ? Shape->GetAttachParent() : nullptr; Parent; Parent = Parent->GetAttachParent())
	{
		if (URafAirVolumeComponent* const Volume = Cast<URafAirVolumeComponent>(Parent))
		{
			return Volume;
		}
	}
	return nullptr;
}

bool URafAirVolumeComponent::HasAirAt(const FVector& Point) const
{
	// full of air until flooding gives volumes a water level
	return true;
}

void URafAirVolumeComponent::GetShapes(TArray<UPrimitiveComponent*>& OutShapes) const
{
	GetOwnPrimitives(OutShapes);
	OutShapes.RemoveAll([](const UPrimitiveComponent* Primitive) { return !IsShape(*Primitive); });
}

void URafAirVolumeComponent::BeginPlay()
{
	Super::BeginPlay();

	TArray<UPrimitiveComponent*> Primitives;
	GetOwnPrimitives(Primitives);

	int32 NumShapes = 0;
	for (UPrimitiveComponent* const Primitive : Primitives)
	{
		if (!IsShape(*Primitive))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s is under the air volume %s without the %s preset, so it holds no air."),
				*GetNameSafe(GetOwner()), *Primitive->GetName(), *GetName(), *ShapeCollisionProfile.ToString());
			continue;
		}

		++NumShapes;

		// the query tests simple collision: a mesh without any, or one using its complex collision as simple, has no inside
		const UBodySetup* const BodySetup = Primitive->GetBodySetup();
		if (!BodySetup || BodySetup->AggGeom.GetElementCount() == 0 || BodySetup->GetCollisionTraceFlag() == CTF_UseComplexAsSimple)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s, a shape of the air volume %s, has no simple collision, so it holds no air."),
				*GetNameSafe(GetOwner()), *Primitive->GetName(), *GetName());
		}
	}
	if (NumShapes == 0)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: the air volume %s has no shape with the %s preset under it, so it holds no air."),
			*GetNameSafe(GetOwner()), *GetName(), *ShapeCollisionProfile.ToString());
	}

	if (URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this))
	{
		Water->RegisterAirVolume(*this);
	}
}

void URafAirVolumeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this))
	{
		Water->UnregisterAirVolume(*this);
	}

	Super::EndPlay(EndPlayReason);
}

void URafAirVolumeComponent::GetOwnPrimitives(TArray<UPrimitiveComponent*>& OutPrimitives) const
{
	OutPrimitives.Reset();

	TArray<USceneComponent*> Descendants;
	GetChildrenComponents(true, Descendants);
	for (USceneComponent* const Descendant : Descendants)
	{
		// a shape belongs to the nearest volume above it, as the water subsystem's query decides
		UPrimitiveComponent* const Primitive = Cast<UPrimitiveComponent>(Descendant);
		if (Primitive && FindVolumeOf(Primitive) == this)
		{
			OutPrimitives.Add(Primitive);
		}
	}
}

bool URafAirVolumeComponent::IsShape(const UPrimitiveComponent& Primitive)
{
	return Primitive.GetCollisionObjectType() == RafObjectChannel_AirVolume && Primitive.IsQueryCollisionEnabled();
}
