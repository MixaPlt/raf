#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RafInteractable.h"
#include "RafItemStack.h"
#include "RafItemDrop.generated.h"

class APawn;
class UStaticMeshComponent;
class URafInteractorComponent;
class URafItemDefinition;

/**
 *  An item stack lying in the world. It simulates physics and replicates, and players pick it up with
 *  Interact: as much as fits goes into their own inventories (URafInventoryUserComponent::AddToOwnInventories),
 *  and the rest stays on the ground.
 *
 *  The server spawns drops: players through URafInventoryUserComponent::RequestDropItem, game code through
 *  SpawnDrop. Drops can also be placed in levels: set Item in the details. The mesh and its scale come from the
 *  item's DropMesh and DropMeshScale. The mesh uses the ItemDrop collision preset: it collides with the world
 *  and other drops and blocks interaction traces, but characters and the camera pass through it.
 *
 *  Aboard vehicles drops aren't handled yet (deferred): a vehicle's hull is one solid physics shape and its
 *  decks are query only, so nothing aboard holds a drop.
 */
UCLASS(Blueprintable)
class ARafItemDrop : public AActor, public IRafInteractable
{
	GENERATED_BODY()

	/** The item's mesh. It's the root and simulates physics. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UStaticMeshComponent> Mesh;

public:

	/** Collision preset of the mesh, defined in Config/DefaultEngine.ini */
	static const FName CollisionProfileName;

	/** Custom depth stencil value written while a local player looks at the drop, so an outline material can pick a color */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Item Drop", meta=(ClampMin="0", ClampMax="255"))
	int32 HighlightStencilValue = 1;

	/** Constructor */
	ARafItemDrop();

	/**
	 *  Server only: spawns a drop of DropClass (ARafItemDrop when null) holding Stack at Transform, moving at Velocity.
	 *  Returns null on clients, for an empty stack, or when spawning fails.
	 */
	static ARafItemDrop* SpawnDrop(UWorld* World, TSubclassOf<ARafItemDrop> DropClass, const FRafItemStack& Stack, const FTransform& Transform, const FVector& Velocity, APawn* DroppedBy);

	/** Returns the radius of a drop of Item, from its drop mesh and scale, for keeping new drops clear of walls */
	static float GetDropRadius(const URafItemDefinition* Item);

	/** Returns what the drop holds */
	UFUNCTION(BlueprintPure, Category="Item Drop")
	FRafItemStack GetItem() const { return Item; }

	/** Server only: changes what the drop holds. An empty stack destroys the drop. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Item Drop")
	void SetItem(const FRafItemStack& NewItem);

	/** Returns the mesh */
	FORCEINLINE UStaticMeshComponent* GetMesh() const { return Mesh; }

	//~ Begin IRafInteractable
	virtual bool CanInteract_Implementation(URafInteractorComponent* Interactor) const override;
	virtual FRafInteractionPrompt GetInteractionPrompt_Implementation(URafInteractorComponent* Interactor) const override;
	virtual void Interact_Implementation(URafInteractorComponent* Interactor) override;
	virtual void BeginFocus_Implementation(URafInteractorComponent* Interactor) override;
	virtual void EndFocus_Implementation(URafInteractorComponent* Interactor) override;
	//~ End IRafInteractable

	/** Replicates the item */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Shows the item's mesh, in the editor and when the drop spawns */
	virtual void OnConstruction(const FTransform& Transform) override;

protected:

	/** On the server, warns about a drop that holds nothing or has no mesh */
	virtual void BeginPlay() override;

	/** What the drop holds. Set it on drops placed in a level. Replicated. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing=OnRep_Item, Category="Item Drop")
	FRafItemStack Item;

	/** Shows the replicated item's mesh */
	UFUNCTION()
	void OnRep_Item();

private:

	/** Sets the mesh and scale from the item's drop mesh settings */
	void ApplyItemVisuals();

	/** Number of local players looking at the drop */
	int32 LocalFocusCount = 0;
};
