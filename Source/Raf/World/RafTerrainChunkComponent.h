#pragma once

#include "CoreMinimal.h"
#include "RafTerrainGrid.h"

class AActor;
class UDynamicMeshComponent;
class UMaterialInterface;
class USceneComponent;
struct FRafTerrainChunkMesh;

/**
 *  Turns a finished chunk's mesh into the component that shows it, and removes that component again. Every machine
 *  gives a near chunk's component the same name and makes it addressable by it, and near chunks collide. Far chunks are
 *  only drawn.
 */
namespace RafTerrainChunkComponent
{
	/** Returns the name every machine gives the component of the chunk of Lod at Key, such as TerrainChunk_12_-3_-1, or TerrainFarChunk_6_-2_-1 for a far chunk */
	FName GetName(const FIntVector& Key, ERafTerrainLod Lod);

	/**
	 *  Creates and registers the component that shows ChunkMesh, owned by Owner and attached to Parent, and moves the
	 *  mesh into it. It's Static, hidden unless bVisible, and uses Material unless that's null. A near chunk's component
	 *  is addressable by its name and has BlockAll collision; a far chunk's has neither.
	 */
	UDynamicMeshComponent* Create(AActor& Owner, USceneComponent& Parent, FRafTerrainChunkMesh& ChunkMesh, ERafTerrainLod Lod, bool bVisible, UMaterialInterface* Material);

	/** Destroys a chunk's component and frees its name, so the chunk can come back under the same name */
	void Destroy(UDynamicMeshComponent& Component);
}
