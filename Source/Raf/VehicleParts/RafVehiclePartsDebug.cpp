// Development console commands for vehicle parts. Left out of shipping builds.

#include "CoreMinimal.h"
#include "RafThrusterComponent.h"
#include "RafVehicle.h"
#include "RafVehicleControl.h"
#include "RafVehiclePartComponent.h"
#include "RafVehiclePartsComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

#if !UE_BUILD_SHIPPING

namespace RafVehiclePartsDebug
{
	/** raf.VehicleParts.Damage <PartId> <Amount>: damages parts with that ID on every vehicle. A negative amount repairs. */
	void Damage(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (Args.Num() < 2 || !World)
		{
			Ar.Log(TEXT("Usage: raf.VehicleParts.Damage <PartId> <Amount>. A negative amount repairs."));
			return;
		}

		// health belongs to the server
		if (World->GetNetMode() == NM_Client)
		{
			Ar.Log(TEXT("raf.VehicleParts.Damage changes server state. Run it in the listen server's window, or here with raf.Debug.ExecOn 0 raf.VehicleParts.Damage <PartId> <Amount>."));
			return;
		}

		const FName PartId(*Args[0]);
		const float Amount = FCString::Atof(*Args[1]);
		int32 NumFound = 0;

		for (TActorIterator<ARafVehicle> It(World); It; ++It)
		{
			const URafVehiclePartsComponent* const Parts = It->GetParts();
			URafVehiclePartComponent* const Part = Parts ? Parts->FindPart(PartId) : nullptr;
			if (!Part)
			{
				continue;
			}

			Part->ApplyDamage(Amount);
			++NumFound;
			Ar.Logf(TEXT("raf.VehicleParts.Damage: '%s' on '%s' has %.0f of %.0f health%s"),
				*PartId.ToString(), *It->GetName(), Part->GetHealth(), Part->MaxHealth, Part->IsBroken() ? TEXT(" and is broken") : TEXT(""));
		}

		if (NumFound == 0)
		{
			Ar.Logf(TEXT("raf.VehicleParts.Damage: no vehicle has a part '%s'. raf.VehicleParts.List lists them."), *PartId.ToString());
		}
	}

	/** raf.VehicleParts.List: lists every vehicle's parts, controls and links, as this machine sees them */
	void List(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World)
		{
			return;
		}

		int32 NumVehicles = 0;

		for (TActorIterator<ARafVehicle> It(World); It; ++It)
		{
			const URafVehiclePartsComponent* const Parts = It->GetParts();
			if (!Parts)
			{
				continue;
			}

			++NumVehicles;
			Ar.Logf(TEXT("Vehicle '%s':"), *It->GetName());

			TArray<URafVehiclePartComponent*> VehicleParts;
			Parts->GetParts(VehicleParts);

			for (const URafVehiclePartComponent* const Part : VehicleParts)
			{
				FString Line = FString::Printf(TEXT("  part '%s' (%s on '%s'): %s, %.0f of %.0f health%s"),
					*Part->GetPartId().ToString(), *Part->GetClass()->GetName(), *GetNameSafe(Part->GetOwner()), Part->IsOn() ? TEXT("on") : TEXT("off"),
					Part->GetHealth(), Part->MaxHealth, Part->IsBroken() ? TEXT(", broken") : TEXT(""));

				if (const URafThrusterComponent* const Thruster = Cast<URafThrusterComponent>(Part))
				{
					Line += FString::Printf(TEXT(", thrust %.0f%%"), Thruster->GetThrustFraction() * 100.0f);
				}

				Ar.Log(Line);
			}

			TArray<IRafVehicleControl*> VehicleControls;
			Parts->GetControls(VehicleControls);

			for (const IRafVehicleControl* const Control : VehicleControls)
			{
				TArray<FName> Outputs;
				Control->GetOutputs(Outputs);

				const FString OutputValues = FString::JoinBy(Outputs, TEXT(", "), [Control](const FName& Output)
				{
					float Value = 0.0f;
					Control->GetOutputValue(Output, Value);
					return FString::Printf(TEXT("%s=%g"), *Output.ToString(), Value);
				});

				Ar.Logf(TEXT("  control '%s': %s"), *Control->GetControlId().ToString(), *OutputValues);
			}

			for (const FRafVehicleLink& Link : Parts->Links)
			{
				Ar.Logf(TEXT("  link %s.%s -> %s.%s x%g"), *Link.Control.ToString(), *Link.Output.ToString(), *Link.Part.ToString(), *Link.Input.ToString(), Link.Scale);
			}
		}

		if (NumVehicles == 0)
		{
			Ar.Log(TEXT("raf.VehicleParts.List: no vehicles in this world."));
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice DamageCommand(
		TEXT("raf.VehicleParts.Damage"),
		TEXT("raf.VehicleParts.Damage <PartId> <Amount>: damages the parts with that ID on every vehicle; a negative amount repairs. Server only: from a client window, use raf.Debug.ExecOn 0."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Damage));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListCommand(
		TEXT("raf.VehicleParts.List"),
		TEXT("raf.VehicleParts.List: lists every vehicle's parts with their health, its controls with their outputs, and its links, as this machine sees them."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&List));
}

#endif // !UE_BUILD_SHIPPING
