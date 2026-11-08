// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RafGameMenuComponent.h"
#include "RafPlayerController.generated.h"

class APawn;
class UInputAction;
class UInputMappingContext;
class URafInventoryComponent;
class URafInventoryScreenComponent;
class UUserWidget;

/**
 *  Basic PlayerController class for a third person game
 *  Manages input mappings
 *
 *  Also owns the input mode for Raf's screens: while the inventory screen or the in-game menu is open, the cursor
 *  shows and input goes to both the game and the UI, and while the menu is open the possessed pawn takes no input.
 */
UCLASS(abstract)
class ARafPlayerController : public APlayerController
{
	GENERATED_BODY()

	/** The player's inventory screen: whether it's open, and the container it shows */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafInventoryScreenComponent> InventoryScreen;

	/** The player's in-game menu: whether it's open, and which page it shows */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafGameMenuComponent> GameMenu;

public:

	/** Constructor */
	ARafPlayerController();

	/** Returns InventoryScreen subobject **/
	FORCEINLINE URafInventoryScreenComponent* GetInventoryScreen() const { return InventoryScreen; }

	/** Returns GameMenu subobject **/
	FORCEINLINE URafGameMenuComponent* GetGameMenu() const { return GameMenu; }

	/** Backs out one layer, from either controls or UI interfaces: a menu page goes back to the menu's buttons, the open menu closes, an open inventory screen closes, and otherwise the menu opens */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoGameMenu();

	/**
	 *  Sets the possessed character's Max Fly Speed on this player's own machine, for raf.Debug.Ghost and raf.Debug.Fly.
	 *  The server sets its copy itself; both must match, or the server corrects the player's movement. Does nothing in
	 *  shipping builds.
	 */
	UFUNCTION(Client, Reliable)
	void ClientDebugSetMaxFlySpeed(float Speed);

protected:

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category ="Input|Input Mappings")
	TArray<UInputMappingContext*> DefaultMappingContexts;

	/** Input Mapping Contexts */
	UPROPERTY(EditAnywhere, Category="Input|Input Mappings")
	TArray<UInputMappingContext*> MobileExcludedMappingContexts;

	/** Game Menu Input Action: opens the in-game menu and backs out of it (DoGameMenu). Bound on the controller, so it works while the pawn's input is off. */
	UPROPERTY(EditAnywhere, Category="Input")
	TObjectPtr<UInputAction> GameMenuAction;

	/** Mobile controls widget to spawn */
	UPROPERTY(EditAnywhere, Category="Input|Touch Controls")
	TSubclassOf<UUserWidget> MobileControlsWidgetClass;

	/** Pointer to the mobile controls widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> MobileControlsWidget;

	/** If true, the player will use UMG touch controls even if not playing on mobile platforms */
	UPROPERTY(EditAnywhere, Config, Category = "Input|Touch Controls")
	bool bForceTouchControls = false;

	/** HUD widget to spawn for local players, for example the interaction prompt or a HUD that contains it */
	UPROPERTY(EditAnywhere, Category="UI")
	TSubclassOf<UUserWidget> HUDWidgetClass;

	/** Pointer to the HUD widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> HUDWidget;

	/** In-game menu widget to spawn for local players, above the HUD. It shows itself while the menu is open. */
	UPROPERTY(EditAnywhere, Category="UI")
	TSubclassOf<UUserWidget> GameMenuWidgetClass;

	/** Pointer to the in-game menu widget */
	UPROPERTY()
	TObjectPtr<UUserWidget> GameMenuWidget;

	/** Gameplay initialization */
	virtual void BeginPlay() override;

	/** Input mapping context setup */
	virtual void SetupInputComponent() override;

	/** Hands the server's reason, such as "Host has left the game.", to the main menu's status line, then goes back to the menu */
	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason) override;

	/**
	 *  On the server, stores the player's record in the world save while their pawn is still possessed, then saves. Runs
	 *  for a client that leaves and for the host's own player when PIE stops or the game quits: both get here before
	 *  their pawn is let go and GameMode::Logout runs.
	 */
	virtual void Destroyed() override;

	/** Returns true if the player should use UMG touch controls */
	bool ShouldUseTouchControls() const;

private:

	/** Updates the cursor and input when the inventory screen opens or closes */
	UFUNCTION()
	void HandleInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container);

	/** Updates the cursor and input when the menu opens, closes or changes page */
	UFUNCTION()
	void HandleGameMenuChanged(bool bIsOpen, ERafGameMenuPage Page);

	/** Moves the menu's input block over to a new pawn */
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* PreviousPawn, APawn* PossessedPawn);

	/** Sets the input mode, the cursor and the pawn's input from the open screens. Local player only. */
	void UpdateUIInput();

	/** True while UpdateUIInput has the cursor showing and input going to both the game and the UI */
	bool bUIInputApplied = false;

	/** Pawn whose input the open menu turned off */
	TWeakObjectPtr<APawn> InputBlockedPawn;
};
