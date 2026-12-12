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
	FString GetFaceName(ERafGridFace Face)
	{
		return StaticEnum<ERafGridFace>()->GetNameStringByValue(static_cast<int64>(Face));
	}

	// The name of the mount an insert on a face stands on, which names its saved state. It's the same from either side
	// of the face: named from the cell on the face's negative side.
	FName MakeInsertMountName(FIntVector Cell, ERafGridFace Face)
	{
		if (!RafMegastructureGrid::IsPositiveFace(Face))
		{
			Cell += RafMegastructureGrid::GetFaceOffset(Face);
			Face = RafMegastructureGrid::GetOppositeFace(Face);
		}
		return *FString::Printf(TEXT("Insert_%d_%d_%d_%s"), Cell.X, Cell.Y, Cell.Z, *GetFaceName(Face));
	}

	// the type of a face's socket, or null where there's none
	const URafMegastructureSocketType* GetSocketType(const FRafPlacedLayout::FSocket& Socket)
	{
		return Socket.Module != INDEX_NONE ? Socket.Socket.Type.Get() : nullptr;
	}
}

FRafPlacedLayout::FRafPlacedLayout(const TArray<FRafMegastructureModulePlacement>& Layout, const TArray<FRafMegastructureInsertPlacement>& Inserts)
{
	using namespace RafMegastructureGrid;

	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafMegastructureModulePlacement& Placement = Layout[Index];
		const ARafMegastructureModule* const Module = Placement.ModuleClass ? Placement.ModuleClass->GetDefaultObject<ARafMegastructureModule>() : nullptr;
		if (!Module)
		{
			continue;
		}
		++ModuleCount;
		for (const FIntVector& Offset : Module->GetFootprint())
		{
			ModuleByCell.FindOrAdd(Placement.Cell + TurnCell(Offset, Placement.Turns), Index);
		}
		for (const FRafMegastructureSocket& Socket : Module->GetSockets())
		{
			const FRafMegastructureSocket Placed = PlaceSocket(Socket, Placement.Cell, Placement.Turns);
			FSocket& Entry = Faces.FindOrAdd(GetFaceKey(Placed.Cell, Placed.Face)).Sockets[IsPositiveFace(Placed.Face) ? 0 : 1];
			if (Entry.Module == INDEX_NONE)
			{
				Entry.Socket = Placed;
				Entry.Module = Index;
			}
		}
	}

	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		if (!Placement.InsertClass)
		{
			continue;
		}
		FFace& Face = Faces.FindOrAdd(GetFaceKey(Placement.Cell, Placement.Face));
		if (Face.InsertIndex == INDEX_NONE)
		{
			Face.InsertIndex = Index;
			Face.Insert = Placement.InsertClass->GetDefaultObject<ARafMegastructureInsert>();
			++InsertCount;
		}
	}
}

const FRafMegastructureSocket* FRafPlacedLayout::FFace::GetSocket(ERafGridFace Face) const
{
	const FSocket& Entry = Sockets[RafMegastructureGrid::IsPositiveFace(Face) ? 0 : 1];
	return Entry.Module != INDEX_NONE ? &Entry.Socket : nullptr;
}

bool FRafPlacedLayout::FFace::IsConnected() const
{
	return Sockets[0].Module != INDEX_NONE && Sockets[1].Module != INDEX_NONE && RafMegastructureGrid::Connect(Sockets[0].Socket, Sockets[1].Socket, Insert);
}

bool FRafPlacedLayout::FFace::InsertFits() const
{
	return Insert && Insert->Fits(GetSocketType(Sockets[0]), GetSocketType(Sockets[1]));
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
	// The parts are in the megastructure's level, so in a streamed level they'd come back with it and BeginPlay would spawn
	// a second set. Their mounts go too, renamed so the next set can have their names before garbage collection runs.
	if (HasAuthority() && (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld))
	{
		for (ARafMegastructurePart* const Part : Parts)
		{
			if (!IsValid(Part))
			{
				continue;
			}
			if (USceneComponent* const Mount = Part->GetRootComponent()->GetAttachParent())
			{
				Mount->DestroyComponent();
				Mount->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
			}
			Part->Destroy();
		}
	}
	Parts.Reset();

	Super::EndPlay(EndPlayReason);
}

void ARafModularMegastructure::SpawnModules()
{
	TSet<FName> MountNames;
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafMegastructureModulePlacement& Placement = Layout[Index];
		if (!Placement.ModuleClass)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: module %d of its layout has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		// named after the module's origin cell, since the megastructure's saved state names a module's after its mount
		const FName MountName = *FString::Printf(TEXT("Module_%d_%d_%d"), Placement.Cell.X, Placement.Cell.Y, Placement.Cell.Z);
		if (MountNames.Contains(MountName))
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: module %d of its layout has its origin on the same cell as an earlier one, so it's left out."), *GetName(), Index);
			continue;
		}
		MountNames.Add(MountName);
		SpawnPart(Placement.ModuleClass, MountName, RafMegastructureGrid::MakeTransform(Placement.Cell, Placement.Turns));
	}
}

void ARafModularMegastructure::SpawnInserts()
{
	using namespace RafMegastructureGrid;

	const FRafPlacedLayout Placed = PlaceLayout();
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		if (!Placement.InsertClass)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		// the layout placed every insert with a class, the first on each face
		const FRafPlacedLayout::FFace& PlacedFace = Placed.Faces.FindChecked(GetFaceKey(Placement.Cell, Placement.Face));
		if (PlacedFace.InsertIndex != Index)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d stands on the same face as an earlier one, so it's left out."), *GetName(), Index);
			continue;
		}
		if (!PlacedFace.InsertFits())
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d, %s, doesn't fit the sockets on face %s of cell %s, so it's left out."),
				*GetName(), Index, *GetNameSafe(Placement.InsertClass), *GetFaceName(Placement.Face), *Placement.Cell.ToString());
			continue;
		}

		// an adapter stands with its Type on its back, whichever side the layout names
		FIntVector Cell = Placement.Cell;
		ERafGridFace Face = Placement.Face;
		if (PlacedFace.Insert->IsAdapter() && PlacedFace.GetSocket(Face)->Type != PlacedFace.Insert->GetType())
		{
			Cell += GetFaceOffset(Face);
			Face = GetOppositeFace(Face);
		}
		const FRafMegastructureSocket* const Near = PlacedFace.GetSocket(Face);
		const FRafMegastructureSocket* const Far = PlacedFace.GetSocket(GetOppositeFace(Face));

		// named after the face, so its saved state stays with the face when the list is reordered
		SpawnPart(Placement.InsertClass, MakeInsertMountName(Placement.Cell, Placement.Face), MakeFaceTransform(Cell, Face, (Near ? Near : Far)->Side));
	}
}

void ARafModularMegastructure::SpawnPart(UClass* Class, FName MountName, const FTransform& Transform)
{
	// the megastructure owns it, so it's relevant wherever the megastructure is
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARafMegastructurePart* const Part = GetWorld()->SpawnActor<ARafMegastructurePart>(Class, Transform * GetActorTransform(), Parameters);
	if (!Part)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: couldn't spawn %s on %s."), *GetName(), *GetNameSafe(Class), *MountName.ToString());
		return;
	}

	// A mount of its own, since the megastructure's saved state names a part's after its mount. It replicates, so clients
	// have it to attach the part to. It stays at the root, so the part's place relative to it is its place on the grid.
	USceneComponent* const Mount = NewObject<USceneComponent>(this, MountName);
	Mount->SetupAttachment(Root);
	Mount->SetIsReplicated(true);
	Mount->RegisterComponent();
	Part->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
	Parts.Add(Part);
}

#if WITH_EDITOR
EDataValidationResult ARafModularMegastructure::IsDataValid(FDataValidationContext& Context) const
{
	using namespace RafMegastructureGrid;

	const uint32 ErrorsBefore = Context.GetNumErrors();
	const FRafPlacedLayout Placed = PlaceLayout();

	// a cell an earlier module fills is that one's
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
			const FIntVector Cell = Placement.Cell + TurnCell(Offset, Placement.Turns);
			const int32 Other = Placed.ModuleByCell.FindChecked(Cell);
			if (Other != Index)
			{
				Context.AddError(FText::Format(LOCTEXT("SharedCell", "Modules {0} and {1} of the layout both fill cell {2}."), Other, Index, FText::FromString(Cell.ToString())));
			}
		}
	}

	// raf.World.GoToMegastructure lands players on the megastructure's origin
	if (Layout.Num() > 0 && !Placed.ModuleByCell.Contains(FIntVector::ZeroValue))
	{
		Context.AddError(LOCTEXT("NoOriginModule", "No module of the layout fills cell (0,0,0), the megastructure's origin."));
	}

	// each insert on a face of its own, with sockets of its types
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		if (!Placement.InsertClass)
		{
			Context.AddError(FText::Format(LOCTEXT("NoInsertClass", "Insert {0} has no class."), Index));
			continue;
		}
		const FText Where = FText::Format(LOCTEXT("InsertFace", "face {0} of cell {1}"), FText::FromString(GetFaceName(Placement.Face)), FText::FromString(Placement.Cell.ToString()));
		const FRafPlacedLayout::FFace& PlacedFace = Placed.Faces.FindChecked(GetFaceKey(Placement.Cell, Placement.Face));
		if (PlacedFace.InsertIndex != Index)
		{
			Context.AddError(FText::Format(LOCTEXT("SharedFace", "Inserts {0} and {1} both stand on {2}."), PlacedFace.InsertIndex, Index, Where));
		}
		else if (!PlacedFace.GetSocket(Placement.Face) && !PlacedFace.GetSocket(GetOppositeFace(Placement.Face)))
		{
			Context.AddError(FText::Format(LOCTEXT("InsertNoSocket", "Insert {0} stands on {1}, where no module has a socket."), Index, Where));
		}
		else if (!PlacedFace.InsertFits())
		{
			Context.AddError(FText::Format(LOCTEXT("InsertMismatch", "Insert {0}, {1}, doesn't fit the sockets on {2}: their types aren't its own."),
				Index, FText::FromString(Placement.InsertClass->GetName()), Where));
		}
	}

	// sockets that meet, once per face
	for (const TPair<FIntVector, FRafPlacedLayout::FFace>& Pair : Placed.Faces)
	{
		const FRafPlacedLayout::FFace& PlacedFace = Pair.Value;
		if (PlacedFace.Sockets[0].Module != INDEX_NONE && PlacedFace.Sockets[1].Module != INDEX_NONE && !PlacedFace.IsConnected())
		{
			Context.AddWarning(FText::Format(LOCTEXT("NoConnection", "Sockets of modules {0} and {1} meet at cell {2} but don't connect: their types or sides differ, and no adapter joins them."),
				PlacedFace.Sockets[0].Module, PlacedFace.Sockets[1].Module, FText::FromString(PlacedFace.Sockets[0].Socket.Cell.ToString())));
		}
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
