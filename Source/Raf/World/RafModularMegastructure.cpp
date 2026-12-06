#include "RafModularMegastructure.h"
#include "Raf.h"
#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafModularMegastructure"

void ARafModularMegastructure::BeginPlay()
{
	// first, so the modules exist when their saved state is read
	if (HasAuthority())
	{
		SpawnModules();
	}

	Super::BeginPlay();
}

void ARafModularMegastructure::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed)
	{
		for (ARafMegastructureModule* const Module : Modules)
		{
			if (IsValid(Module))
			{
				Module->Destroy();
			}
		}
	}
	Modules.Reset();

	Super::EndPlay(EndPlayReason);
}

void ARafModularMegastructure::SpawnModules()
{
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafMegastructureModulePlacement& Placement = Layout[Index];
		if (!Placement.ModuleClass)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: module %d of its layout has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		// A mount of its own, since the megastructure's saved state names a module's after its mount. It replicates,
		// so clients have it to attach the module to. It stays at the root, so the module's place relative to it is
		// its place on the megastructure's grid.
		USceneComponent* const Mount = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Module_%d"), Index));
		Mount->SetupAttachment(Root);
		Mount->SetIsReplicated(true);
		Mount->RegisterComponent();

		// the megastructure owns it, so it's relevant wherever the megastructure is
		FActorSpawnParameters Parameters;
		Parameters.Owner = this;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARafMegastructureModule* const Module = GetWorld()->SpawnActor<ARafMegastructureModule>(Placement.ModuleClass, RafMegastructureGrid::MakeTransform(Placement.Cell, Placement.Turns) * GetActorTransform(), Parameters);
		if (!Module)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: couldn't spawn %s, module %d of its layout."), *GetName(), *GetNameSafe(Placement.ModuleClass), Index);
			continue;
		}
		Module->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
		Modules.Add(Module);
	}
}

#if WITH_EDITOR
EDataValidationResult ARafModularMegastructure::IsDataValid(FDataValidationContext& Context) const
{
	const uint32 ErrorsBefore = Context.GetNumErrors();

	// every module's cells and sockets, in the megastructure's cells
	TMap<FIntVector, int32> ModuleByCell;
	TArray<FRafMegastructureSocket> Sockets;
	TArray<int32> SocketModules;
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafMegastructureModulePlacement& Placement = Layout[Index];
		const ARafMegastructureModule* const Module = Placement.ModuleClass ? Placement.ModuleClass->GetDefaultObject<ARafMegastructureModule>() : nullptr;
		if (!Module)
		{
			Context.AddError(FText::Format(LOCTEXT("NoClass", "Module {0} of the layout has no class."), Index));
			continue;
		}
		for (const FIntVector& Offset : Module->GetFootprint())
		{
			const FIntVector Cell = Placement.Cell + RafMegastructureGrid::TurnCell(Offset, Placement.Turns);
			if (const int32* const Other = ModuleByCell.Find(Cell))
			{
				Context.AddError(FText::Format(LOCTEXT("SharedCell", "Modules {0} and {1} of the layout both fill cell {2}."), *Other, Index, FText::FromString(Cell.ToString())));
			}
			else
			{
				ModuleByCell.Add(Cell, Index);
			}
		}
		for (const FRafMegastructureSocket& Socket : Module->GetSockets())
		{
			Sockets.Add(RafMegastructureGrid::PlaceSocket(Socket, Placement.Cell, Placement.Turns));
			SocketModules.Add(Index);
		}
	}

	// raf.World.GoToMegastructure lands players on the megastructure's origin
	if (Layout.Num() > 0 && !ModuleByCell.Contains(FIntVector::ZeroValue))
	{
		Context.AddError(LOCTEXT("NoOriginModule", "No module of the layout fills cell (0,0,0), the megastructure's origin."));
	}

	// each pair that meets is found once, from its first socket
	for (int32 A = 0; A < Sockets.Num(); ++A)
	{
		for (int32 B = A + 1; B < Sockets.Num(); ++B)
		{
			if (RafMegastructureGrid::Meet(Sockets[A], Sockets[B]) && !RafMegastructureGrid::Connect(Sockets[A], Sockets[B]))
			{
				Context.AddWarning(FText::Format(LOCTEXT("NoConnection", "Sockets of modules {0} and {1} meet at cell {2} but don't connect: their types or sides differ."),
					SocketModules[A], SocketModules[B], FText::FromString(Sockets[A].Cell.ToString())));
			}
		}
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
