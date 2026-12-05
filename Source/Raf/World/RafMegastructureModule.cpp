#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"

ARafMegastructureModule::ARafMegastructureModule()
{
	PrimaryActorTick.bCanEverTick = false;

	// Replicates so clients get the module and its state, wherever its megastructure, its owner, is relevant. It
	// never moves, so its movement doesn't replicate.
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);

	// Movable, like the megastructure's root it attaches under
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}
