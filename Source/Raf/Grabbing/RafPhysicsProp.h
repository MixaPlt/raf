#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafPhysicsProp.generated.h"

class UStaticMeshComponent;
class URafGrabbableComponent;

/**
 *  A loose object players can grab: a mesh that simulates physics, replicated with its movement as item drops are.
 *  A Blueprint subclass sets the mesh, its mass (Mesh > Physics > Mass) and the grabbable's prompt.
 *  Props aren't saved with the world yet.
 */
UCLASS(abstract)
class ARafPhysicsProp : public AActor
{
	GENERATED_BODY()

	/** The prop's mesh. It's the root and simulates physics. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Lets players grab the prop */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<URafGrabbableComponent> Grabbable;

public:

	/** Constructor */
	ARafPhysicsProp();

	/** Returns the mesh */
	FORCEINLINE UStaticMeshComponent* GetMesh() const { return Mesh; }

	/** Returns the grabbable */
	FORCEINLINE URafGrabbableComponent* GetGrabbable() const { return Grabbable; }

	/** Nobody stands on a held prop: other characters hop off it, and its holder, who may land on it, lets go */
	virtual bool CanBeBaseForCharacter(APawn* Pawn) const override;
};
