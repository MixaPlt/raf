#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafInventoryUserComponent.generated.h"

class APawn;
class ARafItemDrop;
class URafInventoryComponent;
class URafItemDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafOpenContainerChangedSignature, URafInventoryComponent*, Container);

/**
 *  Lets a player's pawn use inventories: its own (every URafInventoryComponent on the pawn) and the
 *  container it has open, and drop items from them into the world as ARafItemDrop actors. Lives on the
 *  pawn (already on ARafCharacter).
 *
 *  The Request functions are for the local player's machine, for example the inventory UI. Each one
 *  sends a reliable server RPC, and those that take a slot also send the item the client saw in it. The
 *  server checks that the player may use both inventories, that the slots and count are valid and that
 *  the slot still holds that item, then changes the inventories; rejections are logged to LogRaf. Nothing
 *  is predicted: the client sees the result when the slots replicate.
 *
 *  The open container is server state, replicated to the owning player only. Opening one closes the
 *  previous one, and the server closes it when the pawn's eyes get farther than MaxContainerDistance
 *  from it. The component replicates so it can send server RPCs.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafInventoryUserComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called on the server and on the owning player's machine when a container opens or closes (Container is null) */
	UPROPERTY(BlueprintAssignable, Category="Inventory")
	FRafOpenContainerChangedSignature OnOpenContainerChanged;

	/** Farthest the pawn's eyes can be from an open container. Beyond it the server refuses moves and closes the container. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory", meta=(ClampMin="0", Units="cm"))
	float MaxContainerDistance = 400.0f;

	/** How often the server checks that the pawn is still within MaxContainerDistance of the open container */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory", meta=(ClampMin="0.05", Units="s"))
	float ContainerRangeCheckInterval = 0.25f;

	/** How far in front of the pawn's eyes dropped items appear. A wall closer than that pulls them back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Drop", meta=(ClampMin="0", Units="cm"))
	float DropForwardDistance = 60.0f;

	/** How fast dropped items are tossed the way the pawn looks, on top of the pawn's own velocity */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Drop", meta=(ClampMin="0", Units="cm/s"))
	float DropTossSpeed = 250.0f;

	/** Actor spawned for dropped items. A Blueprint subclass of Raf Item Drop can add effects or physics settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Inventory|Drop")
	TSubclassOf<ARafItemDrop> DropClass;

	/** Constructor */
	URafInventoryUserComponent();

	/** Returns the pawn's own inventories, highest PickupPriority first */
	UFUNCTION(BlueprintCallable, Category="Inventory")
	void GetOwnInventories(TArray<URafInventoryComponent*>& OutInventories) const;

	/** Returns true if Inventory is on this pawn */
	UFUNCTION(BlueprintPure, Category="Inventory")
	bool IsOwnInventory(const URafInventoryComponent* Inventory) const;

	/** Returns how many more of Item fit in the pawn's own inventories. Valid on the server and the owning player's machine. */
	UFUNCTION(BlueprintPure, Category="Inventory")
	int32 GetRoomFor(const URafItemDefinition* Item) const;

	/** Returns the open container, or null. On clients it's known only to the owning player. */
	UFUNCTION(BlueprintPure, Category="Inventory")
	URafInventoryComponent* GetOpenContainer() const { return OpenedContainer; }

	/**
	 *  Asks the server to move Count items from FromSlot of From to ToSlot of To: a move or split into an empty
	 *  slot, a merge onto the same item, or a swap with a different item when moving the whole stack.
	 *  Call it on the local player's machine.
	 */
	UFUNCTION(BlueprintCallable, Category="Inventory")
	void RequestMoveItem(URafInventoryComponent* From, int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count);

	/**
	 *  Asks the server to move a whole slot to "the other side": from the pawn's own inventories into the open
	 *  container, from the container into the pawn's own inventories, or with no container open, between the
	 *  pawn's own inventories. Call it on the local player's machine.
	 */
	UFUNCTION(BlueprintCallable, Category="Inventory")
	void RequestQuickMoveItem(URafInventoryComponent* From, int32 FromSlot);

	/**
	 *  Asks the server to drop Count items from FromSlot of From into the world, tossed from just in front of
	 *  the pawn's eyes. The server checks it like a move. Call it on the local player's machine.
	 */
	UFUNCTION(BlueprintCallable, Category="Inventory")
	void RequestDropItem(URafInventoryComponent* From, int32 FromSlot, int32 Count);

	/** Asks the server to close the open container. Call it on the local player's machine. */
	UFUNCTION(BlueprintCallable, Category="Inventory")
	void RequestCloseContainer();

	/** Server only: opens Container for this player, closing any other. Range is measured to AccessPoint (an interactable or a component), or to the container's actor if null. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	bool OpenContainer(URafInventoryComponent* Container, UObject* AccessPoint);

	/** Server only: closes the open container */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	void CloseContainer();

	/** Server only: adds up to Count of Item to the pawn's own inventories the way pickups do. Returns how many were added. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	int32 AddToOwnInventories(URafItemDefinition* Item, int32 Count);

	/**
	 *  Server only: takes up to Count items out of FromSlot of From and drops them in front of the pawn, without
	 *  the checks a request gets. If the drop can't spawn, the items go back. Returns the drop, or null.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Inventory")
	ARafItemDrop* DropItem(URafInventoryComponent* From, int32 FromSlot, int32 Count);

	/** Replicates the open container to the owning player */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Closes the open container */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Checks and performs a move for the owning client */
	UFUNCTION(Server, Reliable)
	void ServerMoveItem(URafInventoryComponent* From, int32 FromSlot, URafInventoryComponent* To, int32 ToSlot, int32 Count, URafItemDefinition* ExpectedItem);

	/** Checks and performs a quick move for the owning client */
	UFUNCTION(Server, Reliable)
	void ServerQuickMoveItem(URafInventoryComponent* From, int32 FromSlot, URafItemDefinition* ExpectedItem);

	/** Closes the open container for the owning client */
	UFUNCTION(Server, Reliable)
	void ServerCloseContainer();

	/** Checks and performs a drop for the owning client */
	UFUNCTION(Server, Reliable)
	void ServerDropItem(URafInventoryComponent* From, int32 FromSlot, int32 Count, URafItemDefinition* ExpectedItem);

	/** Passes the replicated container on to OnOpenContainerChanged */
	UFUNCTION()
	void OnRep_OpenedContainer();

private:

	/** Returns the owner as a pawn */
	APawn* GetOwnerPawn() const;

	/** Returns true when a local player controls the pawn; logs and returns false otherwise */
	bool CanSendRequests(const TCHAR* FunctionName) const;

	/** Server: returns true if the player may use Inventory right now; logs why not otherwise */
	bool CanUseInventory(const URafInventoryComponent* Inventory, const TCHAR* Action) const;

	/** Server: returns true if FromSlot is valid and still holds ExpectedItem; logs why not otherwise */
	bool CheckSourceSlot(const URafInventoryComponent* From, int32 FromSlot, const URafItemDefinition* ExpectedItem, const TCHAR* Action) const;

	/** Returns the distance from the pawn's eyes to the open container */
	double GetDistanceToOpenContainer() const;

	/** Server timer: closes the container once it's gone or out of range */
	void CheckContainerRange();

	/** Server: adds to Inventories in order, topping up matching stacks everywhere before starting new ones. Returns how many were added. */
	static int32 AddToInventories(TConstArrayView<URafInventoryComponent*> Inventories, URafItemDefinition* Item, int32 Count);

	/** Container this player has open. Replicated to the owning player only. */
	UPROPERTY(ReplicatedUsing=OnRep_OpenedContainer)
	TObjectPtr<URafInventoryComponent> OpenedContainer;

	/** What the container was opened through, for range checks. Server only. */
	UPROPERTY(Transient)
	TObjectPtr<UObject> OpenedContainerAccessPoint;

	/** Server timer that runs CheckContainerRange while a container is open */
	FTimerHandle ContainerRangeTimer;
};
