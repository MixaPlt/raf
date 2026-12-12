#include "RafModularMegastructure.h"
#include "Raf.h"
#include "RafMegastructureInsert.h"
#include "RafMegastructureGridView.h"
#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

#if WITH_EDITOR
#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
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

ERafInsertFit FRafPlacedLayout::PlaceInsert(const FRafMegastructureInsertPlacement& Placement, int32 Index, FTransform& OutTransform) const
{
	using namespace RafMegastructureGrid;

	if (!Placement.InsertClass)
	{
		return ERafInsertFit::NoClass;
	}

	// the constructor placed every insert with a class, the first on each face
	const FFace& PlacedFace = Faces.FindChecked(GetFaceKey(Placement.Cell, Placement.Face));
	if (PlacedFace.InsertIndex != Index)
	{
		return ERafInsertFit::SharedFace;
	}
	if (!PlacedFace.InsertFits())
	{
		return ERafInsertFit::Mismatch;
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
	OutTransform = MakeFaceTransform(Cell, Face, (Near ? Near : Far)->Side);
	return ERafInsertFit::Fits;
}

ARafModularMegastructure::ARafModularMegastructure()
{
#if WITH_EDITORONLY_DATA
	GridView = CreateEditorOnlyDefaultSubobject<URafMegastructureGridViewComponent>(TEXT("GridView"));
	if (GridView)
	{
		GridView->SetupAttachment(Root);
	}
#endif
}

void ARafModularMegastructure::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITOR
	// its Layout or Inserts may have changed
	if (GridView)
	{
		GridView->MarkRenderStateDirty();
	}

	// In editor worlds only: in play the server spawns the parts. Modules and inserts left out of play are left out here.
	const UWorld* const World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		return;
	}
	TSet<FIntVector> Origins;
	for (const FRafMegastructureModulePlacement& Placement : Layout)
	{
		if (Placement.ModuleClass && !Origins.Contains(Placement.Cell))
		{
			Origins.Add(Placement.Cell);
			AddPreviewMeshes(Placement.ModuleClass, RafMegastructureGrid::MakeTransform(Placement.Cell, Placement.Turns));
		}
	}
	const FRafPlacedLayout Placed = PlaceLayout();
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		FTransform InsertTransform;
		if (Placed.PlaceInsert(Inserts[Index], Index, InsertTransform) == ERafInsertFit::Fits)
		{
			AddPreviewMeshes(Inserts[Index].InsertClass, InsertTransform);
		}
	}
#endif
}

#if WITH_EDITOR
void ARafModularMegastructure::AddPreviewMeshes(UClass* Class, const FTransform& Transform)
{
	UBlueprintGeneratedClass* const BlueprintClass = Cast<UBlueprintGeneratedClass>(Class);
	UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(Class, [this, BlueprintClass, &Transform](const UBlueprintGeneratedClass* Current)
	{
		const USimpleConstructionScript* const ConstructionScript = Current->SimpleConstructionScript;
		if (!ConstructionScript)
		{
			return true;
		}
		for (USCS_Node* const Node : ConstructionScript->GetAllNodes())
		{
			// only what shows in play
			const UStaticMeshComponent* const Template = Cast<UStaticMeshComponent>(Node->GetActualComponentTemplate(BlueprintClass));
			if (!Template || !Template->GetStaticMesh() || !Template->GetVisibleFlag() || Template->bHiddenInGame || Template->IsEditorOnly())
			{
				continue;
			}

			// a template's place is relative to its parent in the Blueprint, up to the part's root
			FTransform MeshTransform = Template->GetRelativeTransform();
			for (USCS_Node* Parent = ConstructionScript->FindParentNode(Node); Parent; Parent = ConstructionScript->FindParentNode(Parent))
			{
				if (const USceneComponent* const ParentTemplate = Cast<USceneComponent>(Parent->GetActualComponentTemplate(BlueprintClass)))
				{
					MeshTransform *= ParentTemplate->GetRelativeTransform();
				}
			}

			// made by construction, so the next one removes it; transient, so it's never saved or copied into play
			UStaticMeshComponent* const Preview = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
			Preview->CreationMethod = EComponentCreationMethod::UserConstructionScript;
			Preview->bIsEditorOnly = true;
			Preview->SetMobility(EComponentMobility::Movable);
			Preview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Preview->SetCanEverAffectNavigation(false);
			Preview->SetStaticMesh(Template->GetStaticMesh());
			for (int32 Slot = 0; Slot < Template->GetNumMaterials(); ++Slot)
			{
				Preview->SetMaterial(Slot, Template->GetMaterial(Slot));
			}
			Preview->SetupAttachment(Root);
			Preview->SetRelativeTransform(MeshTransform * Transform);
			Preview->RegisterComponent();
		}
		return true;
	});
}
#endif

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
	const FRafPlacedLayout Placed = PlaceLayout();
	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafMegastructureInsertPlacement& Placement = Inserts[Index];
		if (!Placement.InsertClass)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		FTransform Transform;
		const ERafInsertFit Fit = Placed.PlaceInsert(Placement, Index, Transform);
		if (Fit == ERafInsertFit::SharedFace)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d stands on the same face as an earlier one, so it's left out."), *GetName(), Index);
			continue;
		}
		if (Fit == ERafInsertFit::Mismatch)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: insert %d, %s, doesn't fit the sockets on face %s of cell %s, so it's left out."),
				*GetName(), Index, *GetNameSafe(Placement.InsertClass), *GetFaceName(Placement.Face), *Placement.Cell.ToString());
			continue;
		}

		// named after the face, so its saved state stays with the face when the list is reordered
		SpawnPart(Placement.InsertClass, MakeInsertMountName(Placement.Cell, Placement.Face), Transform);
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
