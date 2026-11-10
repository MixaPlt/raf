#include "RafTerrainChunkComponent.h"
#include "RafTerrainMesher.h"
#include "Raf.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"

namespace RafTerrainChunkComponent
{
	FName GetName(const FIntVector& Key, ERafTerrainLod Lod)
	{
		return FName(*FString::Printf(TEXT("%s_%d_%d_%d"), Lod == ERafTerrainLod::Far ? TEXT("TerrainFarChunk") : TEXT("TerrainChunk"), Key.X, Key.Y, Key.Z));
	}

	UDynamicMeshComponent* Create(AActor& Owner, USceneComponent& Parent, FRafTerrainChunkMesh& ChunkMesh, ERafTerrainLod Lod, bool bVisible, UMaterialInterface* Material)
	{
		const bool bFar = Lod == ERafTerrainLod::Far;

		// Every machine gives a near chunk the same name and makes it addressable by that name, so a reference to it, such as
		// a character's ground in a movement correction, arrives as the receiving machine's own copy. A machine that hasn't
		// built that chunk yet leaves the reference empty until it has, as it does for level objects that aren't loaded.
		// Nothing refers to far chunks, which are only drawn.
		const FName ComponentName = GetName(ChunkMesh.Chunk, Lod);
		if (UObject* const Leftover = FindObjectFast<UObject>(&Owner, ComponentName))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s still existed when its chunk was added again, so it was renamed out of the way."), *Owner.GetName(), *ComponentName.ToString());
			Leftover->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
		}
		UDynamicMeshComponent* const Component = NewObject<UDynamicMeshComponent>(&Owner, ComponentName, RF_Transient);
		if (!bFar)
		{
			Component->SetNetAddressable();
		}

		// Static: the terrain never moves, and character movement treats static ground as an absolute base, so no player
		// ever replicates a reference to this component, which exists only on this machine
		Component->SetMobility(EComponentMobility::Static);
		Component->SetUsingAbsoluteLocation(true);
		Component->SetUsingAbsoluteRotation(true);
		Component->SetUsingAbsoluteScale(true);
		Component->SetupAttachment(&Parent);
		Component->SetRelativeLocation_Direct(ChunkMesh.Origin);

		Component->SetMeshDrawPath(EDynamicMeshDrawPath::StaticDraw);
		Component->SetTangentsType(EDynamicMeshComponentTangentsMode::NoTangents);
		Component->SetCanEverAffectNavigation(false);
		Component->SetVisibility(bVisible);
		if (Material)
		{
			Component->SetMaterial(0, Material);
		}

		if (bFar)
		{
			// Far chunks are always past Detail Radius, where nothing stands on them or traces against them, so they skip
			// collision and its cooking
			Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
			Component->SetDeferredCollisionUpdatesEnabled(true, false);
		}
		else
		{
			Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			Component->bUseAsyncCooking = true;
			Component->SetComplexAsSimpleCollisionEnabled(true, false);
		}

		Component->SetMesh(MoveTemp(ChunkMesh.Mesh));
		Component->RegisterComponent();
		return Component;
	}

	void Destroy(UDynamicMeshComponent& Component)
	{
		Component.DestroyComponent();

		// garbage collection removes the component later, so free its name now in case the chunk comes back before then
		Component.Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	}
}
