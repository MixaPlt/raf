#include "RafModularMegastructure.h"
#include "Raf.h"
#include "RafMegastructureInsert.h"
#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafModularMegastructure"

namespace
{
	// the socket on a cell's face, if any
	const FRafMegastructureSocket* FindSocket(const TArray<FRafMegastructureSocket>& Sockets, const FIntVector& Cell, ERafGridFace Face)
	{
		return Sockets.FindByPredicate([&](const FRafMegastructureSocket& Socket) { return Socket.Cell == Cell && Socket.Face == Face; });
	}

	FString GetFaceName(ERafGridFace Face)
	{
		return StaticEnum<ERafGridFace>()->GetNameStringByValue(static_cast<int64>(Face));
	}

	// The name of the mount an insert on a face stands on, which names its saved state. It's the same from either side
	// of the face: named from the cell on the face's negative side.
	FName MakeInsertMountName(FIntVector Cell, ERafGridFace Face)
	{
		if (Face == ERafGridFace::NegX || Face == ERafGridFace::NegY || Face == ERafGridFace::Down)
		{
			Cell += RafMegastructureGrid::GetFaceOffset(Face);
			Face = RafMegastructureGrid::GetOppositeFace(Face);
		}
		return *FString::Printf(TEXT("Insert_%d_%d_%d_%s"), Cell.X, Cell.Y, Cell.Z, *GetFaceName(Face));
	}
}

void ARafModularMegastructure::BeginPlay()
{
	// first, so the modules and inserts exist when their saved state is read
	if (HasAuthority())
	{
		SpawnModules();
		SpawnInserts();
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
		for (ARafMegastructureInsert* const Insert : InsertActors)
		{
			if (IsValid(Insert))
			{
				Insert->Destroy();
			}
		}
	}
	Modules.Reset();
	InsertActors.Reset();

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

void ARafModularMegastructure::SpawnInserts()
{
	using namespace RafMegastructureGrid;

	const TArray<FRafMegastructureSocket> Sockets = GatherSockets();
	TSet<FName> MountNames;
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		const ARafMegastructureInsert* const Insert = Placement.InsertClass ? Placement.InsertClass->GetDefaultObject<ARafMegastructureInsert>() : nullptr;
		if (!Insert)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		FIntVector Cell = Placement.Cell;
		ERafGridFace Face = Placement.Face;
		const FRafMegastructureSocket* Near = FindSocket(Sockets, Cell, Face);
		const FRafMegastructureSocket* Far = FindSocket(Sockets, Cell + GetFaceOffset(Face), GetOppositeFace(Face));
		if (!Insert->Fits(Near ? Near->Type.Get() : nullptr, Far ? Far->Type.Get() : nullptr))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d, %s, doesn't fit the sockets on face %s of cell %s, so it's left out."),
				*GetName(), Index, *GetNameSafe(Placement.InsertClass), *GetFaceName(Face), *Cell.ToString());
			continue;
		}
		const FName MountName = MakeInsertMountName(Cell, Face);
		if (MountNames.Contains(MountName))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d stands on the same face as an earlier one, so it's left out."), *GetName(), Index);
			continue;
		}
		MountNames.Add(MountName);

		// an adapter stands with its Type on its back, whichever side the layout names
		if (Insert->IsAdapter() && Near->Type != Insert->GetType())
		{
			Cell += GetFaceOffset(Face);
			Face = GetOppositeFace(Face);
			Swap(Near, Far);
		}

		// A mount of its own, named after the face, so its saved state stays with the face when the list is reordered.
		// It replicates and stays at the root, as a module's does.
		USceneComponent* const Mount = NewObject<USceneComponent>(this, MountName);
		Mount->SetupAttachment(Root);
		Mount->SetIsReplicated(true);
		Mount->RegisterComponent();

		FActorSpawnParameters Parameters;
		Parameters.Owner = this;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FTransform Transform = MakeFaceTransform(Cell, Face, (Near ? Near : Far)->Side) * GetActorTransform();
		ARafMegastructureInsert* const Spawned = GetWorld()->SpawnActor<ARafMegastructureInsert>(Placement.InsertClass, Transform, Parameters);
		if (!Spawned)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: couldn't spawn %s, insert %d."), *GetName(), *GetNameSafe(Placement.InsertClass), Index);
			continue;
		}
		Spawned->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
		InsertActors.Add(Spawned);
	}
}

TArray<FRafMegastructureSocket> ARafModularMegastructure::GatherSockets() const
{
	TArray<FRafMegastructureSocket> Sockets;
	for (const FRafMegastructureModulePlacement& Placement : Layout)
	{
		if (const ARafMegastructureModule* const Module = Placement.ModuleClass ? Placement.ModuleClass->GetDefaultObject<ARafMegastructureModule>() : nullptr)
		{
			for (const FRafMegastructureSocket& Socket : Module->GetSockets())
			{
				Sockets.Add(RafMegastructureGrid::PlaceSocket(Socket, Placement.Cell, Placement.Turns));
			}
		}
	}
	return Sockets;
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

	// each insert on a face of its own, with sockets of its types
	TMap<FName, int32> InsertByFace;
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		const ARafMegastructureInsert* const Insert = Placement.InsertClass ? Placement.InsertClass->GetDefaultObject<ARafMegastructureInsert>() : nullptr;
		if (!Insert)
		{
			Context.AddError(FText::Format(LOCTEXT("NoInsertClass", "Insert {0} has no class."), Index));
			continue;
		}
		const FText Where = FText::Format(LOCTEXT("InsertFace", "face {0} of cell {1}"), FText::FromString(GetFaceName(Placement.Face)), FText::FromString(Placement.Cell.ToString()));
		const FName Face = MakeInsertMountName(Placement.Cell, Placement.Face);
		if (const int32* const Other = InsertByFace.Find(Face))
		{
			Context.AddError(FText::Format(LOCTEXT("SharedFace", "Inserts {0} and {1} both stand on {2}."), *Other, Index, Where));
			continue;
		}
		InsertByFace.Add(Face, Index);

		const FRafMegastructureSocket* const Near = FindSocket(Sockets, Placement.Cell, Placement.Face);
		const FRafMegastructureSocket* const Far = FindSocket(Sockets, Placement.Cell + RafMegastructureGrid::GetFaceOffset(Placement.Face), RafMegastructureGrid::GetOppositeFace(Placement.Face));
		if (!Near && !Far)
		{
			Context.AddError(FText::Format(LOCTEXT("InsertNoSocket", "Insert {0} stands on {1}, where no module has a socket."), Index, Where));
		}
		else if (!Insert->Fits(Near ? Near->Type.Get() : nullptr, Far ? Far->Type.Get() : nullptr))
		{
			Context.AddError(FText::Format(LOCTEXT("InsertMismatch", "Insert {0}, {1}, doesn't fit the sockets on {2}: their types aren't its own."),
				Index, FText::FromString(Placement.InsertClass->GetName()), Where));
		}
	}

	// each pair that meets is found once, from its first socket
	for (int32 A = 0; A < Sockets.Num(); ++A)
	{
		for (int32 B = A + 1; B < Sockets.Num(); ++B)
		{
			if (!RafMegastructureGrid::Meet(Sockets[A], Sockets[B]))
			{
				continue;
			}
			const int32* const InsertIndex = InsertByFace.Find(MakeInsertMountName(Sockets[A].Cell, Sockets[A].Face));
			const ARafMegastructureInsert* const Insert = InsertIndex ? Inserts[*InsertIndex].InsertClass->GetDefaultObject<ARafMegastructureInsert>() : nullptr;
			if (!RafMegastructureGrid::Connect(Sockets[A], Sockets[B], Insert))
			{
				Context.AddWarning(FText::Format(LOCTEXT("NoConnection", "Sockets of modules {0} and {1} meet at cell {2} but don't connect: their types or sides differ, and no adapter joins them."),
					SocketModules[A], SocketModules[B], FText::FromString(Sockets[A].Cell.ToString())));
			}
		}
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
