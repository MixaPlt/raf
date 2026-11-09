// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "RafGameMenuComponent.h"
#include "RafPlayerController.generated.h"

class ACharacter;
class APawn;
class ASpectatorPawn;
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
	 *  Server only, for raf.Debug.Noclip. Takes the player out of their character into a spectator pawn that flies
	 *  through everything at Speed in cm/s (0 for the spectator's own speed). The character waits hidden, without
	 *  collision, where it was. Returns false, with the reason in OutError, when there's no character to leave.
	 */
	bool BeginNoclip(float Speed, FString& OutError);

	/**
	 *  Server only, for raf.Debug.Noclip. Puts the player back into their character, moved so its eyes are where the
	 *  spectator is. Returns false, with the reason in OutError, when the character doesn't fit there, such as inside
	 *  rock; the player stays in noclip.
	 */
	bool EndNoclip(FString& OutError);

	/** True while raf.Debug.Noclip has the player out of their character. Known on the server and the player's own machine. */
	bool IsNoclipping() const { return NoclipSpeed > 0.f; }

	/** Speed of the noclip spectator in cm/s, 0 when not in noclip */
	float GetNoclipSpeed() const { return NoclipSpeed; }

	/** Server only: the character the player left for raf.Debug.Noclip, waiting hidden where it was, or null */
	ACharacter* GetNoclipCharacter() const { return NoclipCharacter.Get(); }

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

	/** Replicates the noclip speed to the player's own machine */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** In noclip, the spectator pawn has no collision, so it flies through everything, and moves at the noclip speed */
	virtual ASpectatorPawn* SpawnSpectatorPawn() override;

	/** Hands the server's reason, such as "Host has left the game.", to the main menu's status line, then goes back to the menu */
	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason) override;

	/**
	 *  On the server, stores the player's record in the world save while their pawn is still possessed, then saves. Runs
	 *  for a client that leaves and for the host's own player when PIE stops or the game quits: both get here before
	 *  their pawn is let go and GameMode::Logout runs. A character left for noclip is destroyed here, since the engine
	 *  only takes a possessed pawn away with its player.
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

	/** Moves the menu's input block over to a new pawn, and on a client, follows the server into noclip */
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* PreviousPawn, APawn* PossessedPawn);

	/** Speed of the noclip spectator in cm/s while raf.Debug.Noclip has the player out of their character, 0 otherwise. Replicates to the player's own machine, which spawns the spectator. */
	UPROPERTY(ReplicatedUsing=OnRep_NoclipSpeed)
	float NoclipSpeed = 0.f;

	/** On a client, follows the server into noclip (see UpdateNoclipState) */
	UFUNCTION()
	void OnRep_NoclipSpeed();

	/**
	 *  On a client, enters the spectating state once the server has both turned noclip on and taken the character away,
	 *  whichever reaches it first. Leaving needs nothing here: the server's possession of the character sends
	 *  ClientRestart, which ends spectating.
	 */
	void UpdateNoclipState();

	/** Server only: the character the player left for noclip */
	TWeakObjectPtr<ACharacter> NoclipCharacter;

	/** Sets the input mode, the cursor and the pawn's input from the open screens. Local player only. */
	void UpdateUIInput();

	/** True while UpdateUIInput has the cursor showing and input going to both the game and the UI */
	bool bUIInputApplied = false;

	/** Pawn whose input the open menu turned off */
	TWeakObjectPtr<APawn> InputBlockedPawn;
};
