#include "RafCreatureSpawnComponent.h"
#include "Raf.h"
#include "RafCreature.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

URafCreatureSpawnComponent::URafCreatureSpawnComponent()
{
#if WITH_EDITORONLY_DATA
	// shows where it stands in a Blueprint's viewport
	bVisualizeComponent = true;
#endif
}

void URafCreatureSpawnComponent::BeginPlay()
{
	Super::BeginPlay();

	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	if (!CreatureClass)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s %s's %s has no Creature Class"), RafMachineTag(GetWorld()), *GetOwner()->GetName(), *GetName());
		return;
	}

	// it stands on the floor here, so its capsule's center is half its height up
	const float HalfHeight = CreatureClass.GetDefaultObject()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	GetWorld()->SpawnActor<ARafCreature>(CreatureClass, GetComponentLocation() + FVector(0.0, 0.0, HalfHeight),
		FRotator(0.0f, GetComponentRotation().Yaw, 0.0f), Parameters);
}
