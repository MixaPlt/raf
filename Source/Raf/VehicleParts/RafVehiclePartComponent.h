#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "RafSaveable.h"
#include "RafVehiclePartComponent.generated.h"

class AController;
class ARafVehicle;
class UDamageType;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRafPartHealthChangedSignature, float, Health, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRafPartSwitchedSignature, bool, bIsOn);

/** One input of a vehicle part. Links drive it; with nothing linked, it reads its default, and a broken link reads 0. */
struct FRafVehiclePartInput
{
	/** Name that links use, for example Throttle */
	FName Name;

	/** Value while no link drives the input */
	float DefaultValue = 0.0f;

	/** Lowest value the input takes */
	float MinValue = 0.0f;

	/** Highest value the input takes */
	float MaxValue = 1.0f;
};

/** A part's inputs. Parts have only a few, so they fit inline. */
using FRafVehiclePartInputs = TArray<FRafVehiclePartInput, TInlineAllocator<4>>;

/**
 *  Base class for vehicle parts: engines and thrusters now, fins and turrets later. Parts usually live in an
 *  attachment Blueprint (ARafVehicleAttachment) mounted on the vehicle, but can sit directly on a vehicle too.
 *
 *  A part is a primitive with no shape of its own that groups the part's pieces under it: meshes players see,
 *  stand on and aim at, and its switch (URafPartSwitchComponent), which turns it on and off directly. It's a
 *  primitive so that, once attachments are welded, hull shapes under it can weld through it.
 *
 *  Each part has its own on/off state and health, and stops working when switched off or broken. Remote controls
 *  will drive its inputs through the vehicle's links. The vehicle's Parts component (URafVehiclePartsComponent)
 *  finds every part on the vehicle and its attachments, updates them on the server and applies their forces on
 *  every machine.
 *
 *  The on/off state and health are saved with the vehicle (see Source/Raf/Save). Subclasses mark their own
 *  state SaveGame.
 */
UCLASS(Abstract, ClassGroup=(Raf))
class URafVehiclePartComponent : public UPrimitiveComponent, public IRafSaveable
{
	GENERATED_BODY()

public:

	/** Called on every machine when health changes: on the server when it's set, on clients when it replicates */
	UPROPERTY(BlueprintAssignable, Category="Vehicle Part")
	FRafPartHealthChangedSignature OnHealthChanged;

	/** Called on every machine when the part is switched on or off: on the server when it's set, on clients when it replicates */
	UPROPERTY(BlueprintAssignable, Category="Vehicle Part")
	FRafPartSwitchedSignature OnSwitched;

	/** ID that the vehicle's links use. Leave empty to name it after its mount and component, like LeftEngine.Thruster, or after the component alone when it sits directly on the vehicle. Must be unique within the vehicle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle Part")
	FName PartId;

	/** Health the part starts with. It stops working when its health reaches 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Vehicle Part", meta=(ClampMin="1"))
	float MaxHealth = 100.0f;

	/** Constructor */
	URafVehiclePartComponent();

	/** Returns the ID that links use: PartId, or a name built from the mount and the component when PartId is empty */
	UFUNCTION(BlueprintPure, Category="Vehicle Part")
	FName GetPartId() const;

	/** Returns true while the part is switched on */
	UFUNCTION(BlueprintPure, Category="Vehicle Part")
	bool IsOn() const { return bIsOn; }

	/** Switches the part on or off. Server only; called from a constructor, it sets the starting state. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Vehicle Part")
	void SetIsOn(bool bNewIsOn);

	/** Returns the current health */
	UFUNCTION(BlueprintPure, Category="Vehicle Part")
	float GetHealth() const { return Health; }

	/** Returns true once health has reached 0. A broken part doesn't work. */
	UFUNCTION(BlueprintPure, Category="Vehicle Part")
	bool IsBroken() const { return Health <= 0.0f; }

	/** Removes health, or gives it back with a negative amount. Server only. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Vehicle Part")
	void ApplyDamage(float Amount);

	/** Returns the vehicle the part is on: the actor at the root of its attachment, or null */
	UFUNCTION(BlueprintPure, Category="Vehicle Part")
	ARafVehicle* GetVehicle() const;

	/** Returns Component, or the nearest component above it in its actor, that is a T, or null. Switches, propellers and damage find their part this way. */
	template<typename T>
	static T* FindInActorAbove(USceneComponent* Component)
	{
		const AActor* const Owner = Component ? Component->GetOwner() : nullptr;
		for (USceneComponent* Each = Component; Each && Each->GetOwner() == Owner; Each = Each->GetAttachParent())
		{
			if (T* const Found = Cast<T>(Each))
			{
				return Found;
			}
		}
		return nullptr;
	}

	/** Lists the part's inputs with their defaults and ranges. Subclasses add theirs. */
	virtual void GetInputs(FRafVehiclePartInputs& OutInputs) const {}

	/** Server: forgets the linked input values from the last update, so inputs nothing drives anymore read their defaults */
	void ResetInputs();

	/** Server: adds a linked value to an input. Values from several links add up. */
	void AddInputValue(FName Input, float Value);

	/** Server: returns an input's linked value clamped to its range, or its default when nothing is linked. 0 for unknown inputs. */
	float GetInputValue(FName Input) const;

	/** Server: advances the part's replicated state by DeltaTime, from its inputs */
	virtual void UpdatePart(float DeltaTime) {}

	/**
	 *  Every machine: returns the force the part applies at its location now, in newtons, in world space. Build it
	 *  only from replicated state, or from what every machine can work out, like the vehicle's velocity: clients
	 *  push their copy of the hull with it, so it has to match what the server applies.
	 */
	virtual FVector GetForce() const { return FVector::ZeroVector; }

	/** Replicates health and the on/off state */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** After the world save restored the part: keeps health within MaxHealth, then broadcasts OnSwitched and OnHealthChanged as replication would */
	virtual void OnRafLoaded_Implementation() override;

protected:

	/** Starts at full health on every machine, before replication can say otherwise */
	virtual void InitializeComponent() override;

	/** Starts taking point damage that hits the part's pieces, on the server */
	virtual void BeginPlay() override;

	/** Whether the part is switched on. Set the starting state here. Replicated, and saved with the vehicle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing=OnRep_IsOn, SaveGame, Category="Vehicle Part")
	bool bIsOn = false;

	/** Current health. Replicated, and saved with the vehicle. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, ReplicatedUsing=OnRep_Health, SaveGame, Category="Vehicle Part")
	float Health = 100.0f;

	/** Passes the replicated on/off state on to OnSwitched */
	UFUNCTION()
	void OnRep_IsOn();

	/** Passes replicated health on to OnHealthChanged */
	UFUNCTION()
	void OnRep_Health();

private:

	/** Takes point damage that hit this part's pieces: the hits whose nearest part above the hit component is this one */
	UFUNCTION()
	void OnOwnerTakePointDamage(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation, UPrimitiveComponent* HitComponent, FName BoneName, FVector ShotFromDirection, const UDamageType* DamageType, AActor* DamageCauser);

	/** Values that links sent to the inputs since the last ResetInputs, on the server */
	TMap<FName, float> LinkedInputValues;
};
