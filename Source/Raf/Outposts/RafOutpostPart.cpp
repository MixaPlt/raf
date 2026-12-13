#include "RafOutpostPart.h"
#include "Components/SceneComponent.h"

ARafOutpostPart::ARafOutpostPart()
{
	PrimaryActorTick.bCanEverTick = false;

	// Replicates so clients get the part and its state, wherever its outpost, its owner, is relevant. It never
	// moves, so its movement doesn't replicate, and it's dormant until its state changes.
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);
	NetDormancy = DORM_DormantAll;

	// Static, like the mount it attaches to: a part never moves, and Static components attach only under Static ones
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}
