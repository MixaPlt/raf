#include "RafVehiclePartsComponent.h"
#include "RafThrusterComponent.h"
#include "RafVehicle.h"
#include "RafVehicleControl.h"
#include "RafVehiclePartComponent.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Net/UnrealNetwork.h"
#include "Raf.h"

namespace RafVehiclePartsPrivate
{
	TAutoConsoleVariable<bool> CVarDebugVehicleParts(
		TEXT("raf.VehicleParts.Debug"),
		false,
		TEXT("Draws every vehicle part's ID, health, on/off state and thrust, and each vehicle's hull mass, from the state this machine has."));

	/** Unreal's physics works in kg*cm/s^2; parts work in newtons */
	constexpr double NewtonsToUnrealForce = 100.0;

	/** Returns the vehicle and every actor attached to it, directly or through other attached actors */
	void GetVehicleActors(const AActor& Vehicle, TArray<AActor*>& OutActors)
	{
		Vehicle.GetAttachedActors(OutActors, true, true);
		OutActors.Insert(const_cast<AActor*>(&Vehicle), 0);
	}

	/** Returns the part in Parts with this ID, or null */
	URafVehiclePartComponent* FindPartIn(const TArray<URafVehiclePartComponent*>& Parts, FName PartId)
	{
		URafVehiclePartComponent* const* const Found = Parts.FindByPredicate([PartId](const URafVehiclePartComponent* Part)
		{
			return Part->GetPartId() == PartId;
		});

		return Found ? *Found : nullptr;
	}

	/** Returns the control in Controls with this ID, or null */
	IRafVehicleControl* FindControlIn(const TArray<IRafVehicleControl*>& Controls, FName ControlId)
	{
		IRafVehicleControl* const* const Found = Controls.FindByPredicate([ControlId](const IRafVehicleControl* Control)
		{
			return Control->GetControlId() == ControlId;
		});

		return Found ? *Found : nullptr;
	}
}

URafVehiclePartsComponent::URafVehiclePartsComponent()
{
	// forces have to be in before the physics step that uses them. Ticks on clients too: they push their own copy
	// of the hull with the parts' forces
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	// replicates the links
	SetIsReplicatedByDefault(true);
}

void URafVehiclePartsComponent::GetParts(TArray<URafVehiclePartComponent*>& OutParts) const
{
	OutParts.Reset();

	const AActor* const Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// collected rather than registered: a child actor spawned during play runs BeginPlay before it's attached
	TArray<AActor*> Actors;
	RafVehiclePartsPrivate::GetVehicleActors(*Owner, Actors);

	for (const AActor* const Actor : Actors)
	{
		TInlineComponentArray<URafVehiclePartComponent*> ActorParts(Actor);
		OutParts.Append(ActorParts);
	}
}

void URafVehiclePartsComponent::GetControls(TArray<IRafVehicleControl*>& OutControls) const
{
	OutControls.Reset();

	const AActor* const Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	TArray<AActor*> Actors;
	RafVehiclePartsPrivate::GetVehicleActors(*Owner, Actors);

	for (const AActor* const Actor : Actors)
	{
		TInlineComponentArray<UActorComponent*> Components(Actor);
		for (UActorComponent* const Component : Components)
		{
			// a control without an ID, such as a plain seat, controls nothing
			IRafVehicleControl* const Control = Cast<IRafVehicleControl>(Component);
			if (Control && !Control->GetControlId().IsNone())
			{
				OutControls.Add(Control);
			}
		}
	}
}

URafVehiclePartComponent* URafVehiclePartsComponent::FindPart(FName PartId) const
{
	TArray<URafVehiclePartComponent*> CurrentParts;
	GetParts(CurrentParts);

	return RafVehiclePartsPrivate::FindPartIn(CurrentParts, PartId);
}

IRafVehicleControl* URafVehiclePartsComponent::FindControl(FName ControlId) const
{
	TArray<IRafVehicleControl*> CurrentControls;
	GetControls(CurrentControls);

	return RafVehiclePartsPrivate::FindControlIn(CurrentControls, ControlId);
}

void URafVehiclePartsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const ARafVehicle* const Vehicle = Cast<ARafVehicle>(GetOwner());
	UPrimitiveComponent* const Hull = Vehicle ? Vehicle->GetHull() : nullptr;
	if (!Hull)
	{
		return;
	}

	// on the server, attachments are spawned and attached by the first tick; on clients, each one marks the cache dirty
	// as its attachment replicates (ARafVehicleAttachment::OnRep_AttachmentReplication)
	if (bPartsDirty)
	{
		RefreshParts();
	}

	if (Vehicle->HasAuthority())
	{
		if (!bValidated)
		{
			ValidateSetup();
			bValidated = true;
		}

		UpdateParts(DeltaTime);
	}

	// clients push their copy of the hull with the same forces as the server, from the parts' replicated state,
	// so physics replication has little left to correct
	ApplyForces(*Hull);

#if ENABLE_DRAW_DEBUG
	if (RafVehiclePartsPrivate::CVarDebugVehicleParts.GetValueOnGameThread())
	{
		DrawDebug(*Hull);
	}
#endif
}

void URafVehiclePartsComponent::RefreshParts()
{
	bPartsDirty = false;

	TArray<URafVehiclePartComponent*> CurrentParts;
	GetParts(CurrentParts);
	CachedParts.Reset(CurrentParts.Num());
	CachedParts.Append(CurrentParts);

	// only the server applies links. One whose control is missing still drives its input, with 0
	ResolvedLinks.Reset();
	const AActor* const Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || Links.IsEmpty())
	{
		return;
	}

	TArray<IRafVehicleControl*> CurrentControls;
	GetControls(CurrentControls);

	for (const FRafVehicleLink& Link : Links)
	{
		IRafVehicleControl* const Control = RafVehiclePartsPrivate::FindControlIn(CurrentControls, Link.Control);
		URafVehiclePartComponent* const Part = RafVehiclePartsPrivate::FindPartIn(CurrentParts, Link.Part);
		if (Part)
		{
			ResolvedLinks.Add({ TWeakInterfacePtr<IRafVehicleControl>(Control), Link.Output, Part, Link.Input, Link.Scale });
		}
	}
}

void URafVehiclePartsComponent::UpdateParts(float DeltaTime)
{
	// forget the last update's values, so inputs that nothing drives anymore fall back to their defaults
	for (const TWeakObjectPtr<URafVehiclePartComponent>& Part : CachedParts)
	{
		if (Part.IsValid())
		{
			Part->ResetInputs();
		}
	}

	for (const FRafResolvedVehicleLink& Link : ResolvedLinks)
	{
		const IRafVehicleControl* const Control = Link.Control.Get();
		URafVehiclePartComponent* const Part = Link.Part.Get();

		if (!Part)
		{
			continue;
		}

		// a broken link (control or output gone) stops what it drives rather than leaving the input at its default
		float Value = 0.0f;
		if (!Control || !Control->GetOutputValue(Link.Output, Value))
		{
			Value = 0.0f;
		}
		Part->AddInputValue(Link.Input, Value * Link.Scale);
	}

	for (const TWeakObjectPtr<URafVehiclePartComponent>& Part : CachedParts)
	{
		if (Part.IsValid())
		{
			Part->UpdatePart(DeltaTime);
		}
	}
}

void URafVehiclePartsComponent::ApplyForces(UPrimitiveComponent& Hull) const
{
	// parts keep running while the hull doesn't simulate, but their forces only move a simulating hull
	if (!Hull.IsSimulatingPhysics())
	{
		return;
	}

	// parts in attachments push the hull at their own position, welded or not
	for (const TWeakObjectPtr<URafVehiclePartComponent>& Part : CachedParts)
	{
		const FVector Force = Part.IsValid() ? Part->GetForce() : FVector::ZeroVector;
		if (!Force.IsNearlyZero())
		{
			Hull.AddForceAtLocation(Force * RafVehiclePartsPrivate::NewtonsToUnrealForce, Part->GetComponentLocation());
		}
	}
}

void URafVehiclePartsComponent::ValidateSetup() const
{
	const FString VehicleName = GetNameSafe(GetOwner());

	TArray<URafVehiclePartComponent*> CurrentParts;
	GetParts(CurrentParts);

	TArray<IRafVehicleControl*> CurrentControls;
	GetControls(CurrentControls);

	TSet<FName> PartIds;
	for (const URafVehiclePartComponent* const Part : CurrentParts)
	{
		bool bAlreadyUsed = false;
		PartIds.Add(Part->GetPartId(), &bAlreadyUsed);

		if (bAlreadyUsed)
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': two parts have the ID '%s', so links reach only one of them. Give one of them another Part Id."),
				*VehicleName, *Part->GetPartId().ToString());
		}
	}

	TSet<FName> ControlIds;
	for (const IRafVehicleControl* const Control : CurrentControls)
	{
		bool bAlreadyUsed = false;
		ControlIds.Add(Control->GetControlId(), &bAlreadyUsed);

		if (bAlreadyUsed)
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': two controls have the ID '%s', so links read only one of them. Give one of them another Control Id."),
				*VehicleName, *Control->GetControlId().ToString());
		}
	}

	TSet<FName> LinkedControls;
	for (int32 Index = 0; Index < Links.Num(); ++Index)
	{
		const FRafVehicleLink& Link = Links[Index];
		LinkedControls.Add(Link.Control);

		if (const IRafVehicleControl* const Control = RafVehiclePartsPrivate::FindControlIn(CurrentControls, Link.Control))
		{
			TArray<FName> Outputs;
			Control->GetOutputs(Outputs);

			if (!Outputs.Contains(Link.Output))
			{
				UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': link %d reads output '%s', which control '%s' doesn't have. Its outputs: %s."),
					*VehicleName, Index, *Link.Output.ToString(), *Link.Control.ToString(), *FString::JoinBy(Outputs, TEXT(", "), [](const FName& Name) { return Name.ToString(); }));
			}
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': link %d reads control '%s', which the vehicle doesn't have."),
				*VehicleName, Index, *Link.Control.ToString());
		}

		if (const URafVehiclePartComponent* const Part = RafVehiclePartsPrivate::FindPartIn(CurrentParts, Link.Part))
		{
			FRafVehiclePartInputs Inputs;
			Part->GetInputs(Inputs);

			if (!Inputs.ContainsByPredicate([&Link](const FRafVehiclePartInput& Input) { return Input.Name == Link.Input; }))
			{
				UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': link %d drives input '%s', which part '%s' doesn't have. Its inputs: %s."),
					*VehicleName, Index, *Link.Input.ToString(), *Link.Part.ToString(), *FString::JoinBy(Inputs, TEXT(", "), [](const FRafVehiclePartInput& Input) { return Input.Name.ToString(); }));
			}
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': link %d drives part '%s', which the vehicle doesn't have."),
				*VehicleName, Index, *Link.Part.ToString());
		}
	}

	for (const FName& ControlId : ControlIds)
	{
		if (!LinkedControls.Contains(ControlId))
		{
			UE_LOG(LogRaf, Warning, TEXT("Vehicle '%s': no link reads control '%s', so it doesn't operate anything. Add a link to the vehicle's Parts component."),
				*VehicleName, *ControlId.ToString());
		}
	}
}

void URafVehiclePartsComponent::DrawDebug(const UPrimitiveComponent& Hull) const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = GetWorld();

	// 0 draws for one frame; a negative duration would never expire
	DrawDebugString(World, Hull.GetComponentLocation(), FString::Printf(TEXT("Mass %.0f kg"), Hull.GetMass()), nullptr, FColor::White, 0.0f, true);

	for (const TWeakObjectPtr<URafVehiclePartComponent>& WeakPart : CachedParts)
	{
		const URafVehiclePartComponent* const Part = WeakPart.Get();
		if (!Part)
		{
			continue;
		}

		const FVector Location = Part->GetComponentLocation();
		const FColor Color = Part->IsBroken() ? FColor::Red : (Part->IsOn() ? FColor::Green : FColor::Silver);
		FString Label = FString::Printf(TEXT("%s %s %.0f/%.0f"), *Part->GetPartId().ToString(), Part->IsOn() ? TEXT("on") : TEXT("off"), Part->GetHealth(), Part->MaxHealth);

		if (const URafThrusterComponent* const Thruster = Cast<URafThrusterComponent>(Part))
		{
			// the arrow shows which way the thruster pushes the vehicle, longer with more thrust
			const float Thrust = Thruster->GetThrustFraction();
			const FVector Direction = Thruster->GetForwardVector() * (Thrust < 0.0f ? -1.0 : 1.0);
			const double Length = 50.0 + 250.0 * FMath::Abs(Thrust);
			DrawDebugDirectionalArrow(World, Location, Location + Direction * Length, 40.0f, FMath::IsNearlyZero(Thrust) ? FColor::Silver : FColor::Orange, false, -1.0f, 0, 3.0f);

			Label += FString::Printf(TEXT(" thrust %.0f%%"), Thrust * 100.0f);
		}

		DrawDebugString(World, Location + FVector(0.0, 0.0, 80.0), Label, nullptr, Color, 0.0f, true);
	}
#endif
}

void URafVehiclePartsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(URafVehiclePartsComponent, Links);
}

void URafVehiclePartsComponent::OnRafLoaded_Implementation()
{
	// the saved links may name parts or controls the vehicle no longer has, so they get the first tick's checks again
	bValidated = false;
	MarkPartsDirty();
}
