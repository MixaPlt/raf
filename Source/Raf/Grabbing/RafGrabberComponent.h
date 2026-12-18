#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "RafGrabberComponent.generated.h"

class APawn;
class URafGrabbableComponent;

/**
 *  Lets a pawn hold a grabbable in front of its eyes, let go of it and throw it. Grabbing goes through the pawn's
 *  interactor (Grab on a grabbable's prompt), and the server's URafGrabbableComponent::Holder says what the pawn holds.
 *
 *  The server and the holder's own machine pull the held item toward the hold point before physics, each its own copy.
 *  Every machine adds the item's mass to the pawn's, so a held item can't lift whoever stands on it.
 *  The holder's machine lets go and throws at once, then tells the server.
 */
UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafGrabberComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	/** How far from the eyes, along the view, the held item is pulled to */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0", Units="cm"))
	float HoldDistance = 150.0f;

	/** The strongest pull on the held item, its weight included, so heavier items drag instead of lifting: 300 N lifts about 30 kg */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0", Units="Newtons"))
	float HoldForce = 300.0f;

	/** How quickly the held item settles at the hold point while the pull is under Hold Force: the time constant of a critically damped spring. Shorter is stiffer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0.01", Units="s"))
	float HoldResponseTime = 0.1f;

	/** The server lets go when the held item's center gets farther than this from the hold point, such as when it's wedged behind a wall */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0", Units="cm"))
	float BreakDistance = 300.0f;

	/** Impulse a throw gives the held item along the view, in newton-seconds: 100 throws 12 kg at about 8 m/s */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0")) // no Units: the header tool accepts no impulse units
	float ThrowImpulse = 100.0f;

	/** Angular damping of the held item while it's held, so it turns freely but settles quickly. Its own comes back when it's let go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Grabbing", meta=(ClampMin="0"))
	float HeldAngularDamping = 5.0f;

	/** Constructor */
	URafGrabberComponent();

	/** Returns the item the pawn holds, or null */
	UFUNCTION(BlueprintPure, Category="Grabbing")
	URafGrabbableComponent* GetHeldItem() const { return HeldItem.Get(); }

	/** Returns where the held item is pulled to: Hold Distance from the pawn's eyes along its view */
	UFUNCTION(BlueprintPure, Category="Grabbing")
	FVector GetHoldPoint() const;

	/** Lets go of the held item. Call it on the local player's machine, for example from input. */
	UFUNCTION(BlueprintCallable, Category="Grabbing")
	void Release();

	/** Throws the held item along the view. Call it on the local player's machine, for example from input. */
	UFUNCTION(BlueprintCallable, Category="Grabbing")
	void Throw();

	/** Pulls the held item, on the server and the holder's machine */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:

	/** Pulls after the pawn has moved, from where it is this frame */
	virtual void BeginPlay() override;

	/** A pawn that goes lets go */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Asks the server to let go of the held item */
	UFUNCTION(Server, Reliable)
	void ServerRelease();

	/** Asks the server to throw the held item along Direction, the holder's view */
	UFUNCTION(Server, Reliable)
	void ServerThrow(FVector_NetQuantizeNormal Direction);

private:

	friend class URafGrabbableComponent;

	/** Every machine: the pawn now holds Item. Weighs the pawn down with it and damps its turning; the server and the local player pull it from now on. */
	void StartHolding(URafGrabbableComponent* Item);

	/** Every machine: the pawn no longer holds Item, if it did. Undoes StartHolding. */
	void StopHolding(URafGrabbableComponent* Item);

	/** Pushes Item along Direction with Throw Impulse */
	void AddThrowImpulse(const URafGrabbableComponent& Item, const FVector& Direction) const;

	/** Returns the owner as a pawn */
	APawn* GetOwnerPawn() const;

	/** Returns true when a local player controls the pawn */
	bool IsLocalPlayerGrabber() const;

	/** The item the pawn holds, from its Holder */
	TWeakObjectPtr<URafGrabbableComponent> HeldItem;

	/** Mass added to the pawn's movement for the held item, in kg */
	float AddedMass = 0.0f;

	/** The held item's own angular damping, put back when it's let go */
	float ItemAngularDamping = 0.0f;

	/** The hold point last tick, to move the item with it */
	FVector LastHoldPoint = FVector::ZeroVector;

	/** False until the first pull of a hold has a last hold point */
	bool bHasLastHoldPoint = false;
};
