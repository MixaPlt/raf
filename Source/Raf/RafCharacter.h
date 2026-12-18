// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "RafCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class URafVehiclePassengerComponent;
class URafVehicleSeatUserComponent;
class URafInteractorComponent;
class URafInventoryComponent;
class URafInventoryUserComponent;
class URafCameraZoomComponent;
class URafGrabberComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A simple player-controllable third person character
 *  Implements a controllable orbiting camera
 */
UCLASS(abstract)
class ARafCharacter : public ACharacter
{
	GENERATED_BODY()

	/** Camera boom positioning the camera behind the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USpringArmComponent* CameraBoom;

	/** Follow camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FollowCamera;

	/** Moves the camera boom closer or farther on the local player's machine */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafCameraZoomComponent> CameraZoom;

	/** Tells gameplay which vehicle the character rides. The movement component, URafCharacterMovementComponent, makes it ride. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafVehiclePassengerComponent> VehiclePassenger;

	/** Takes vehicle seats, and sends the seat the player's input while seated */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafVehicleSeatUserComponent> VehicleSeatUser;

	/** Finds interactables the character looks at and interacts with them */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafInteractorComponent> Interactor;

	/** Main inventory. Picked-up items go here before the hotbar. Replicates to the owning player only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafInventoryComponent> Inventory;

	/** Hotbar, an inventory of its own. Takes picked-up items only when the main inventory is full. Replicates to the owning player only. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafInventoryComponent> Hotbar;

	/** Moves items between the character's inventories and the container it has open */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafInventoryUserComponent> InventoryUser;

	/** Holds grabbed items in front of the character, lets go of them and throws them */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<URafGrabberComponent> Grabber;

protected:

	/** Jump Input Action. A swimmer holding it moves up. */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* JumpAction;

	/** Crouch Input Action. A swimmer holding it moves down; on foot it does nothing yet. */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* CrouchAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* MouseLookAction;

	/** Interact Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* InteractAction;

	/** Toggle Inventory Input Action */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* ToggleInventoryAction;

	/** Camera Zoom Input Action, an Axis1D: positive moves the camera closer */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* ZoomAction;

	/** Grab Input Action: grabs what the character looks at, or lets go of the held item */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* GrabAction;

	/** Attack Input Action. For now it throws the held item. */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* AttackAction;

	/** Secondary Attack Input Action. For now it lets go of the held item. */
	UPROPERTY(EditAnywhere, Category="Input")
	UInputAction* SecondaryAttackAction;

public:

	/** Constructor. Swaps in URafCharacterMovementComponent, which lets the character ride vehicles. */
	ARafCharacter(const FObjectInitializer& ObjectInitializer);

	/**
	 *  Server only: stops replicating ground that never moves and can't be sent, such as generated terrain chunks, which
	 *  each machine builds for itself, and ground that's gone. Clients told about ground they can't find would stop
	 *  simulating this character.
	 */
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;

	/** Also counts the attachments mounted on the vehicle the character rides, so they don't block it while it follows the vehicle. Pawn net relevancy asks this too. */
	virtual bool IsBasedOnActor(const AActor* Other) const override;

protected:

	/** Every role: updates riding after the movement base changed */
	virtual void BaseChange() override;

	/** Initialize input action bindings */
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

protected:

	/** Called for movement input */
	void Move(const FInputActionValue& Value);

	/** Called for looking input */
	void Look(const FInputActionValue& Value);

	/** Called for camera zoom input */
	void Zoom(const FInputActionValue& Value);

	/** Called while Jump is held: swims up */
	void SwimUp(const FInputActionValue& Value);

	/** Called while Crouch is held: swims down */
	void SwimDown(const FInputActionValue& Value);

public:

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles look inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoLook(float Yaw, float Pitch);

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump pressed inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

	/** Moves a swimmer straight up (Up 1) or down (Up -1), from either controls or UI interfaces. In a seat, it's the seat's up and down. Does nothing on foot. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoSwimVertical(float Up);

	/** Handles interact inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoInteract();

	/** Opens or closes the inventory screen, from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoToggleInventory();

	/** Moves the camera Steps zoom steps closer (negative: farther), from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoZoom(float Steps);

	/** Grabs what the character looks at, or lets go of the held item, from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoGrab();

	/** Throws the held item, from either controls or UI interfaces. Does nothing while the inventory screen is open. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoAttack();

	/** Lets go of the held item, from either controls or UI interfaces. Does nothing while the inventory screen is open. */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoSecondaryAttack();

public:

	/** Returns CameraBoom subobject **/
	FORCEINLINE class USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/** Returns FollowCamera subobject **/
	FORCEINLINE class UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	/** Returns VehiclePassenger subobject **/
	FORCEINLINE URafVehiclePassengerComponent* GetVehiclePassenger() const { return VehiclePassenger; }

	/** Returns Interactor subobject **/
	FORCEINLINE URafInteractorComponent* GetInteractor() const { return Interactor; }

	/** Returns Inventory subobject **/
	FORCEINLINE URafInventoryComponent* GetInventory() const { return Inventory; }

	/** Returns Hotbar subobject **/
	FORCEINLINE URafInventoryComponent* GetHotbar() const { return Hotbar; }

	/** Returns InventoryUser subobject **/
	FORCEINLINE URafInventoryUserComponent* GetInventoryUser() const { return InventoryUser; }

	/** Returns Grabber subobject **/
	FORCEINLINE URafGrabberComponent* GetGrabber() const { return Grabber; }
};

