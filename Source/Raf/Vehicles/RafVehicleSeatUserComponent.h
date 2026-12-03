#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafVehicleSeatUserComponent.generated.h"

class AController;
class APawn;
class URafVehicleSeatComponent;

/**
 *  Lets a character take vehicle seats (URafVehicleSeatComponent). Lives on ARafCharacter.
 *
 *  The server decides who sits where: Seat replicates to every machine, and the character's movement component
 *  holds it at the seat. While seated, the owning player's machine gathers the movement input ARafCharacter routes
 *  here and sends it to the server when it changes, where it becomes the seat's outputs.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafVehicleSeatUserComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** Constructor */
	URafVehicleSeatUserComponent();

	/** Returns the seat the character is in, or null */
	UFUNCTION(BlueprintPure, Category="Seat")
	URafVehicleSeatComponent* GetSeat() const { return Seat; }

	/** Server only: seats the character in NewSeat, or lets it stand up with null */
	void SetSeat(URafVehicleSeatComponent* NewSeat);

	/** Owning player's machine: adds this frame's input for the seat: X forward, Y right, Z up */
	void AddSeatInput(const FVector& SeatInput);

	/** Owning player's machine: sends the frame's input to the server when it changed */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Replicates the seat */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:

	/** Starts following who controls the pawn */
	virtual void BeginPlay() override;

	/** Server: frees the seat when the character goes away */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Seat the character is in. The server sets it, and it replicates to every machine. */
	UPROPERTY(ReplicatedUsing=OnRep_Seat)
	TObjectPtr<URafVehicleSeatComponent> Seat;

	/** Runs HandleSeatChanged on clients */
	UFUNCTION()
	void OnRep_Seat();

	/** Every machine: tells the movement component and the local player's interactor about the seat */
	void HandleSeatChanged();

	/** Server: frees the seat when the player stops controlling the pawn, as in noclip */
	UFUNCTION()
	void OnPawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	/** Sets the seat's outputs from the owning player's input */
	UFUNCTION(Server, Reliable)
	void ServerSetSeatInput(FVector_NetQuantize100 SeatInput);

	/** Input gathered since the last tick */
	FVector PendingInput = FVector::ZeroVector;

	/** Input the server has */
	FVector SentInput = FVector::ZeroVector;
};
