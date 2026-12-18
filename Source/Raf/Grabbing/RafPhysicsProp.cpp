#include "RafPhysicsProp.h"
#include "RafGrabbableComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"

ARafPhysicsProp::ARafPhysicsProp()
{
	PrimaryActorTick.bCanEverTick = false;

	// clients see the prop move through replication, as drops do
	bReplicates = true;
	SetReplicatingMovement(true);

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	Mesh->SetSimulatePhysics(true);
	Mesh->SetCanEverAffectNavigation(false);

	// a character landing on a prop shoves it hard, so keep it from tunnelling through thin floors, as drops are kept
	Mesh->BodyInstance.bUseCCD = true;

	Grabbable = CreateDefaultSubobject<URafGrabbableComponent>(TEXT("Grabbable"));
	Grabbable->SetupAttachment(Mesh);
}

bool ARafPhysicsProp::CanBeBaseForCharacter(APawn* Pawn) const
{
	const APawn* const Holder = Grabbable->GetHolder();
	return !Holder || Holder == Pawn;
}
