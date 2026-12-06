#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RafSaveable.h"
#include "RafVehicleControl.h"
#include "UObject/WeakInterfacePtr.h"
#include "RafVehiclePartsComponent.generated.h"

class UPrimitiveComponent;
class URafVehiclePartComponent;

/** Connects a control's output to a part's input. Both are found by ID within the vehicle. */
USTRUCT(BlueprintType)
struct FRafVehicleLink
{
	GENERATED_BODY()

	/** ID of the control that sends the value, for example Helm */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Link")
	FName Control;

	/** Which of the control's outputs, for example Throttle */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Link")
	FName Output;

	/** ID of the part that receives the value, for example LeftEngine.Thruster */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Link")
	FName Part;

	/** Which of the part's inputs, for example Throttle */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Link")
	FName Input;

	/** What the output's value is multiplied by on the way. -1 turns it around, so one output can drive two thrusters in opposite directions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame, Category="Link")
	float Scale = 1.0f;
};

/** A link with its control and part found, so the server doesn't look them up every tick */
struct FRafResolvedVehicleLink
{
	TWeakInterfacePtr<IRafVehicleControl> Control;
	FName Output;
	TWeakObjectPtr<URafVehiclePartComponent> Part;
	FName Input;
	float Scale = 1.0f;
};

/**
 *  Runs a vehicle's parts. ARafVehicle creates it as "Parts".
 *
 *  It finds the parts (URafVehiclePartComponent) and remote controls (IRafVehicleControl) on the vehicle and on
 *  every actor attached to it, such as attachments mounted with Child Actor components, and keeps them until
 *  something calls MarkPartsDirty: the first tick, a load, an attachment arriving on a client. Every tick before
 *  physics, the server sets each part's inputs from the links and updates the parts. Then every machine pushes
 *  its own copy of the hull with the parts' forces, which come from replicated state, so clients' hulls move as
 *  the server's does. Links connect control outputs to part inputs by ID; they're data, so players will be able
 *  to rewire them. A part's own switch doesn't use them: it acts on its part directly.
 */
UCLASS(ClassGroup=(Raf))
class URafVehiclePartsComponent : public UActorComponent, public IRafSaveable
{
	GENERATED_BODY()

public:

	/** Which remote control outputs drive which part inputs. Owned by the server, replicated, and saved with the vehicle, since players will rewire them. Values from several links into one input add up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, SaveGame, Category="Vehicle|Parts")
	TArray<FRafVehicleLink> Links;

	/** Constructor */
	URafVehiclePartsComponent();

	/** Collects the parts on the vehicle and on every actor attached to it */
	void GetParts(TArray<URafVehiclePartComponent*>& OutParts) const;

	/** Collects the remote controls on the vehicle and on every actor attached to it */
	void GetControls(TArray<IRafVehicleControl*>& OutControls) const;

	/** Returns the part with this ID on the vehicle or its attachments, or null */
	UFUNCTION(BlueprintPure, Category="Vehicle|Parts")
	URafVehiclePartComponent* FindPart(FName PartId) const;

	/** Returns the remote control with this ID on the vehicle or its attachments, or null */
	IRafVehicleControl* FindControl(FName ControlId) const;

	/** Finds the parts, controls and links again on the next tick. Call it after attaching or detaching an attachment, or changing Links, during play. */
	void MarkPartsDirty() { bPartsDirty = true; }

	/** Server: runs the links and updates the parts. Every machine: applies the parts' forces, and debug drawing. */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Replicates the links */
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** After the world save restored the links: finds them again and checks them on the next server tick */
	virtual void OnRafLoaded_Implementation() override;

private:

	/** Finds the parts again, and on the server the links' controls and parts */
	void RefreshParts();

	/** Server: sets part inputs from the links and updates the parts */
	void UpdateParts(float DeltaTime);

	/** Every machine: adds each part's force to the hull at the part's location */
	void ApplyForces(UPrimitiveComponent& Hull) const;

	/** Logs duplicate IDs, links to unknown IDs or ports, and controls that no link uses */
	void ValidateSetup() const;

	/** Draws each part's ID, health, on/off state and thrust, and the hull's mass, for raf.VehicleParts.Debug */
	void DrawDebug(const UPrimitiveComponent& Hull) const;

	/** True once ValidateSetup has run */
	bool bValidated = false;

	/** Parts found by the last RefreshParts */
	TArray<TWeakObjectPtr<URafVehiclePartComponent>> CachedParts;

	/** Server: Links with their controls and parts, from the last RefreshParts. Links to a control or part the vehicle doesn't have are left out. */
	TArray<FRafResolvedVehicleLink> ResolvedLinks;

	/** True until RefreshParts runs again */
	bool bPartsDirty = true;
};
