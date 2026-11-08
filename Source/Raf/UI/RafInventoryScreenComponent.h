#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafInventoryScreenComponent.generated.h"

class AController;
class APawn;
class APlayerController;
class URafInventoryComponent;
class URafInventoryUserComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRafInventoryScreenChangedSignature, bool, bIsOpen, URafInventoryComponent*, Container);

/**
 *  The local player's inventory screen: whether it's open, and which container it shows next to the
 *  player's own inventory. Lives on ARafPlayerController, so it outlives pawns. It holds no items and
 *  doesn't replicate: the inventory system owns the open container.
 *
 *  - Tab (ARafCharacter::DoToggleInventory) calls Toggle on the local player's machine.
 *  - It follows the possessed pawn's URafInventoryUserComponent. When that opens a container (after
 *    the player interacts with one), the screen opens showing it. When the container closes, the
 *    screen drops it and keeps showing the player's own inventory.
 *  - Closing the screen asks the server to close the open container too.
 *  - While open, ARafPlayerController shows the cursor and sends input to both the game and the UI:
 *    the player can still move, and mouse look works while a mouse button is held.
 *
 *  URafHUDWidget shows and hides the inventory panels from OnInventoryScreenChanged.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafInventoryScreenComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Called on the local player's machine when the screen opens, closes, or changes container */
	UPROPERTY(BlueprintAssignable, Category="Inventory Screen")
	FRafInventoryScreenChangedSignature OnInventoryScreenChanged;

	/** Constructor */
	URafInventoryScreenComponent();

	/** Returns the inventory screen on Controller, or null */
	static URafInventoryScreenComponent* FindForController(const AController* Controller);

	/** Opens the screen if it's closed and closes it if it's open. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Inventory Screen")
	void Toggle();

	/** Opens the screen with the player's own inventory, plus any container the inventory system has open. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Inventory Screen")
	void Open();

	/** Closes the screen, and asks the server to close the open container. Local player only. */
	UFUNCTION(BlueprintCallable, Category="Inventory Screen")
	void Close();

	/** Returns true while the screen is open */
	UFUNCTION(BlueprintPure, Category="Inventory Screen")
	bool IsOpen() const { return bIsOpen; }

	/** Returns the container shown next to the player's inventory, or null */
	UFUNCTION(BlueprintPure, Category="Inventory Screen")
	URafInventoryComponent* GetContainer() const { return CurrentContainer.Get(); }

protected:

	/** Starts following the possessed pawn */
	virtual void BeginPlay() override;

	/** Stops following it */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Moves over to the new pawn's inventory user */
	UFUNCTION()
	void OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);

	/** Opens the screen for a new container, or drops a closed one */
	UFUNCTION()
	void OnOpenContainerChanged(URafInventoryComponent* Container);

	/** Listens to the inventory user on Pawn, or to nothing if Pawn is null or has none */
	void FollowPawn(APawn* Pawn);

	/** Changes the state and broadcasts */
	void SetScreenState(bool bNewIsOpen, URafInventoryComponent* NewContainer);

	/** Returns the owner as a player controller */
	APlayerController* GetPlayerController() const;

	/** Returns true when the owner is the local player's controller */
	bool IsLocalPlayerScreen() const;

	/** True while the screen is open */
	bool bIsOpen = false;

	/** Container shown next to the player's inventory */
	TWeakObjectPtr<URafInventoryComponent> CurrentContainer;

	/** The possessed pawn's inventory user, which owns the open container */
	TWeakObjectPtr<URafInventoryUserComponent> InventoryUser;
};
