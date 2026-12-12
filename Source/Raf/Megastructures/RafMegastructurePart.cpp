#include "RafMegastructurePart.h"
#include "Components/SceneComponent.h"

ARafMegastructurePart::ARafMegastructurePart()
{
	PrimaryActorTick.bCanEverTick = false;

	// Replicates so clients get the part and its state, wherever its megastructure, its owner, is relevant. It never
	// moves, so its movement doesn't replicate, and it's dormant until its state changes.
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);
	NetDormancy = DORM_DormantAll;

	// Movable, like the megastructure's root it attaches under
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}
