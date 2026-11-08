#include "RafInteractionLibrary.h"
#include "RafInteractable.h"
#include "Components/MeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"

namespace RafInteractionPrivate
{
	/** Returns the actor an interactable component or actor belongs to */
	AActor* GetInteractableOwner(UObject* Interactable)
	{
		if (AActor* Actor = Cast<AActor>(Interactable))
		{
			return Actor;
		}

		const UActorComponent* Component = Cast<UActorComponent>(Interactable);
		return Component ? Component->GetOwner() : nullptr;
	}
}

bool URafInteractionLibrary::IsInteractable(const UObject* Object)
{
	return Object && Object->Implements<URafInteractable>();
}

UObject* URafInteractionLibrary::FindInteractable(UPrimitiveComponent* HitComponent)
{
	if (!HitComponent)
	{
		return nullptr;
	}

	// a primitive can be an interactable itself
	if (IsInteractable(HitComponent))
	{
		return HitComponent;
	}

	AActor* const Owner = HitComponent->GetOwner();
	if (!Owner)
	{
		return nullptr;
	}

	const USceneComponent* const Root = Owner->GetRootComponent();

	// an interactable covers the component it's attached to and everything under that component, so
	// walking up from the hit finds the one attached closest to it first. The walk stays inside the
	// actor, so an actor attached to another one doesn't pick up the other actor's interactables
	for (USceneComponent* Level = HitComponent; Level && Level->GetOwner() == Owner; Level = Level->GetAttachParent())
	{
		for (USceneComponent* Child : Level->GetAttachChildren())
		{
			if (Child && Child->GetOwner() == Owner && IsInteractable(Child))
			{
				return Child;
			}
		}

		// an interactable root isn't attached to anything, so it covers the whole actor
		if (Level == Root && IsInteractable(Level))
		{
			return Level;
		}
	}

	return IsInteractable(Owner) ? Owner : nullptr;
}

void URafInteractionLibrary::GetCoveredPrimitives(UObject* Interactable, TArray<UPrimitiveComponent*>& OutPrimitives)
{
	OutPrimitives.Reset();

	const AActor* const Owner = RafInteractionPrivate::GetInteractableOwner(Interactable);
	if (!Owner || !IsInteractable(Interactable))
	{
		return;
	}

	// the covered primitives are exactly the ones whose hits resolve to this interactable
	TInlineComponentArray<UPrimitiveComponent*> Primitives(Owner);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (FindInteractable(Primitive) == Interactable)
		{
			OutPrimitives.Add(Primitive);
		}
	}
}

double URafInteractionLibrary::GetDistanceToInteractable(UObject* Interactable, const FVector& Point)
{
	TArray<UPrimitiveComponent*> Covered;
	GetCoveredPrimitives(Interactable, Covered);

	if (Covered.Num() > 0)
	{
		double ClosestDistanceSquared = TNumericLimits<double>::Max();
		for (const UPrimitiveComponent* Primitive : Covered)
		{
			ClosestDistanceSquared = FMath::Min(ClosestDistanceSquared, Primitive->Bounds.GetBox().ComputeSquaredDistanceToPoint(Point));
		}

		return FMath::Sqrt(ClosestDistanceSquared);
	}

	// nothing covered, so measure to the interactable itself
	if (const USceneComponent* SceneComponent = Cast<USceneComponent>(Interactable))
	{
		return FVector::Dist(SceneComponent->GetComponentLocation(), Point);
	}

	if (const AActor* Actor = Cast<AActor>(Interactable))
	{
		return FVector::Dist(Actor->GetActorLocation(), Point);
	}

	return TNumericLimits<double>::Max();
}

void URafInteractionLibrary::SetHighlighted(UObject* Interactable, bool bHighlighted, int32 StencilValue)
{
	TArray<UPrimitiveComponent*> Covered;
	GetCoveredPrimitives(Interactable, Covered);

	for (UPrimitiveComponent* Primitive : Covered)
	{
		// only meshes render; collision shapes and volumes have nothing to outline
		if (UMeshComponent* Mesh = Cast<UMeshComponent>(Primitive))
		{
			if (bHighlighted)
			{
				Mesh->SetCustomDepthStencilValue(StencilValue);
			}

			Mesh->SetRenderCustomDepth(bHighlighted);
		}
	}
}
