#include "RafOutpost.h"
#include "Raf.h"
#include "RafOutpostInsert.h"
#include "RafOutpostGridView.h"
#include "RafOutpostModule.h"
#include "RafSaveComponent.h"
#include "RafSaveSubsystem.h"
#include "Components/SceneComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

#if WITH_EDITOR
#include "Components/StaticMeshComponent.h"
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafOutpost"

namespace
{
	FString GetFaceName(ERafGridFace Face)
	{
		return StaticEnum<ERafGridFace>()->GetNameStringByValue(static_cast<int64>(Face));
	}

	// The name of the mount a module stands on, which names its saved state: after its origin cell, so the state stays
	// with the module when the layout is reordered
	FName MakeModuleMountName(const FIntVector& Cell)
	{
		return *FString::Printf(TEXT("Module_%d_%d_%d"), Cell.X, Cell.Y, Cell.Z);
	}

	// The name of the mount an insert on a face stands on, which names its saved state. It's the same from either side
	// of the face: named from the cell on the face's negative side.
	FName MakeInsertMountName(FIntVector Cell, ERafGridFace Face)
	{
		if (!RafOutpostGrid::IsPositiveFace(Face))
		{
			Cell += RafOutpostGrid::GetFaceOffset(Face);
			Face = RafOutpostGrid::GetOppositeFace(Face);
		}
		return *FString::Printf(TEXT("Insert_%d_%d_%d_%s"), Cell.X, Cell.Y, Cell.Z, *GetFaceName(Face));
	}

	// Whether actors of Class get a Raf Save, from C++ or from a Blueprint's Components panel
	bool HasSaveComponent(UClass* Class)
	{
		if (Class->GetDefaultObject<AActor>()->FindComponentByClass<URafSaveComponent>())
		{
			return true;
		}
		bool bFound = false;
		UBlueprintGeneratedClass::ForEachGeneratedClassInHierarchy(Class, [&bFound](const UBlueprintGeneratedClass* Current)
		{
			if (const USimpleConstructionScript* const ConstructionScript = Current->SimpleConstructionScript)
			{
				for (const USCS_Node* const Node : ConstructionScript->GetAllNodes())
				{
					bFound |= Node->ComponentClass && Node->ComponentClass->IsChildOf<URafSaveComponent>();
				}
			}
			return !bFound;
		});
		return bFound;
	}
}

FRafPlacedLayout::FRafPlacedLayout(const TArray<FRafOutpostModulePlacement>& Layout, const TArray<FRafOutpostInsertPlacement>& Inserts)
{
	using namespace RafOutpostGrid;

	TMap<FIntVector, int32> ModuleByOrigin;
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafOutpostModulePlacement& Placement = Layout[Index];
		const ARafOutpostModule* const Module = Placement.ModuleClass ? Placement.ModuleClass->GetDefaultObject<ARafOutpostModule>() : nullptr;
		if (!Module)
		{
			Errors.Add(FText::Format(LOCTEXT("NoClass", "Module {0} of the layout has no class, so it's left out."), Index));
			continue;
		}

		// the outpost saves its parts' state; with a Raf Save of its own, a part is saved again as an actor spawned in play
		if (HasSaveComponent(Placement.ModuleClass))
		{
			Errors.Add(FText::Format(LOCTEXT("ModuleSave", "Module {0} of the layout, {1}, has a Raf Save, so every load would spawn a stray copy of it. Remove it: the outpost saves its modules."),
				Index, FText::FromString(Placement.ModuleClass->GetName())));
		}

		// a module's mount is named after its origin cell, so only the first module on one stands
		const int32 First = ModuleByOrigin.FindOrAdd(Placement.Cell, Index);
		if (First != Index)
		{
			Errors.Add(FText::Format(LOCTEXT("SharedOrigin", "Modules {0} and {1} of the layout both have their origin on cell {2}, so module {1} is left out."),
				First, Index, FText::FromString(Placement.Cell.ToString())));
			continue;
		}

		// a cell an earlier module fills is that one's
		for (const FIntVector& Offset : Module->GetFootprint())
		{
			const FIntVector Cell = Placement.Cell + TurnCell(Offset, Placement.Turns);
			const int32 Other = ModuleByCell.FindOrAdd(Cell, Index);
			if (Other != Index)
			{
				Errors.Add(FText::Format(LOCTEXT("SharedCell", "Modules {0} and {1} of the layout both fill cell {2}."), Other, Index, FText::FromString(Cell.ToString())));
			}
		}
		for (const FRafOutpostSocket& Socket : Module->GetSockets())
		{
			const FRafOutpostSocket Placed = PlaceSocket(Socket, Placement.Cell, Placement.Turns);
			FSocket& Entry = Faces.FindOrAdd(GetFaceKey(Placed.Cell, Placed.Face)).Sockets[IsPositiveFace(Placed.Face) ? 0 : 1];
			if (Entry.Module == INDEX_NONE)
			{
				Entry.Socket = Placed;
				Entry.Module = Index;
			}
		}
		Parts.Add({ Placement.ModuleClass, MakeModuleMountName(Placement.Cell), MakeTransform(Placement.Cell, Placement.Turns) });
		++ModuleCount;
	}

	// raf.World.GoToOutpost lands players on the outpost's origin
	if (Layout.Num() > 0 && !ModuleByCell.Contains(FIntVector::ZeroValue))
	{
		Errors.Add(LOCTEXT("NoOriginModule", "No module of the layout fills cell (0,0,0), the outpost's origin."));
	}

	for (int32 Index = 0; Index < Inserts.Num(); ++Index)
	{
		const FRafOutpostInsertPlacement& Placement = Inserts[Index];
		const ARafOutpostInsert* const Insert = Placement.InsertClass ? Placement.InsertClass->GetDefaultObject<ARafOutpostInsert>() : nullptr;
		if (!Insert)
		{
			Errors.Add(FText::Format(LOCTEXT("NoInsertClass", "Insert {0} has no class, so it's left out."), Index));
			continue;
		}
		if (HasSaveComponent(Placement.InsertClass))
		{
			Errors.Add(FText::Format(LOCTEXT("InsertSave", "Insert {0}, {1}, has a Raf Save, so every load would spawn a stray copy of it. Remove it: the outpost saves its inserts."),
				Index, FText::FromString(Placement.InsertClass->GetName())));
		}

		// the first insert listed on a face is the face's
		const FText Where = FText::Format(LOCTEXT("InsertFace", "face {0} of cell {1}"), FText::FromString(GetFaceName(Placement.Face)), FText::FromString(Placement.Cell.ToString()));
		FFace& Face = Faces.FindOrAdd(GetFaceKey(Placement.Cell, Placement.Face));
		if (Face.InsertIndex != INDEX_NONE)
		{
			Errors.Add(FText::Format(LOCTEXT("SharedFace", "Inserts {0} and {1} both stand on {2}, so insert {1} is left out."), Face.InsertIndex, Index, Where));
			continue;
		}
		Face.InsertIndex = Index;

		// it fits sockets of its own types
		const FRafOutpostSocket* Near = Face.GetSocket(Placement.Face);
		const FRafOutpostSocket* Far = Face.GetSocket(GetOppositeFace(Placement.Face));
		if (!Near && !Far)
		{
			Errors.Add(FText::Format(LOCTEXT("InsertNoSocket", "Insert {0} stands on {1}, where no module has a socket, so it's left out."), Index, Where));
			continue;
		}
		if (!Insert->Fits(Near ? Near->Type.Get() : nullptr, Far ? Far->Type.Get() : nullptr))
		{
			Errors.Add(FText::Format(LOCTEXT("InsertMismatch", "Insert {0}, {1}, doesn't fit the sockets on {2}, so it's left out: their types aren't its own."),
				Index, FText::FromString(Placement.InsertClass->GetName()), Where));
			continue;
		}
		Face.Insert = Insert;

		// an adapter stands with its Type on its back, whichever side the layout names
		FIntVector Cell = Placement.Cell;
		ERafGridFace CellFace = Placement.Face;
		if (Insert->IsAdapter() && Near->Type != Insert->GetType())
		{
			Cell += GetFaceOffset(CellFace);
			CellFace = GetOppositeFace(CellFace);
			Swap(Near, Far);
		}
		Parts.Add({ Placement.InsertClass, MakeInsertMountName(Placement.Cell, Placement.Face), MakeFaceTransform(Cell, CellFace, (Near ? Near : Far)->Side) });
		++InsertCount;
	}

	// sockets that meet, once per face
	for (const TPair<FIntVector, FFace>& Pair : Faces)
	{
		const FFace& Face = Pair.Value;
		if (Face.Sockets[0].Module != INDEX_NONE && Face.Sockets[1].Module != INDEX_NONE && !Face.IsConnected())
		{
			Warnings.Add(FText::Format(LOCTEXT("NoConnection", "Sockets of modules {0} and {1} meet at cell {2} but don't connect: their types or sides differ, and no adapter joins them."),
				Face.Sockets[0].Module, Face.Sockets[1].Module, FText::FromString(Face.Sockets[0].Socket.Cell.ToString())));
		}
	}
}

const FRafOutpostSocket* FRafPlacedLayout::FFace::GetSocket(ERafGridFace Face) const
{
	const FSocket& Entry = Sockets[RafOutpostGrid::IsPositiveFace(Face) ? 0 : 1];
	return Entry.Module != INDEX_NONE ? &Entry.Socket : nullptr;
}

bool FRafPlacedLayout::FFace::IsConnected() const
{
	return Sockets[0].Module != INDEX_NONE && Sockets[1].Module != INDEX_NONE && RafOutpostGrid::Connect(Sockets[0].Socket, Sockets[1].Socket, Insert);
}

ARafOutpost::ARafOutpost()
{
	PrimaryActorTick.bCanEverTick = false;

	// every client gets every outpost, with its state; there are few, and they never move
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);

	// Dormant after it reaches each client, with its mounts, until Force Net Update wakes it, as a toggle's Set Is On
	// does. Not dormant from the start: a placed one's mounts are made at play.
	NetDormancy = DORM_DormantAll;

	// Static, since an outpost never moves. What moves in it, such as a door's leaf, is Movable under a Static parent.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	// for a copy placed in a level by hand; without its transform, which would undo moving it in the level
	Save = CreateDefaultSubobject<URafSaveComponent>(TEXT("Save"));
	Save->bSaveTransform = false;

#if WITH_EDITORONLY_DATA
	GridView = CreateEditorOnlyDefaultSubobject<URafOutpostGridViewComponent>(TEXT("GridView"));
	if (GridView)
	{
		GridView->SetupAttachment(Root);
	}
#endif
}

void ARafOutpost::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION(ARafOutpost, Region, COND_InitialOnly);
}

void ARafOutpost::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITOR
	// its Layout or Inserts may have changed
	if (GridView)
	{
		GridView->MarkRenderStateDirty();
	}

	// in editor worlds only: in play the server spawns the parts
	const UWorld* const World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		return;
	}
	const FRafPlacedLayout Placed = PlaceLayout();
	for (const FRafPlacedLayout::FPart& Part : Placed.Parts)
	{
		AddPreviewMeshes(Part.Class, Part.Transform);
	}
#endif
}

#if WITH_EDITOR
void ARafOutpost::AddPreviewMeshes(UClass* Class, const FTransform& Transform)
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

void ARafOutpost::BeginPlay()
{
	// first, so the modules and inserts exist when their saved state is read
	if (HasAuthority())
	{
		const FRafPlacedLayout Placed = PlaceLayout();
		for (const FText& Error : Placed.Errors)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s"), *GetName(), *Error.ToString());
		}
		for (const FText& Warning : Placed.Warnings)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: %s"), *GetName(), *Warning.ToString());
		}
		for (const FRafPlacedLayout::FPart& Part : Placed.Parts)
		{
			SpawnPart(Part.Class, Part.MountName, Part.Transform);
		}
	}

	Super::BeginPlay();

	if (!HasAuthority() || !bPlanned)
	{
		return;
	}

	// The generator saves it and everything attached to it, containers with a Raf Save of their own included, so the
	// world save keeps no record of them. That leaves out the outpost's own Raf Save, which is there for
	// the copies placed in a level by hand.
	if (URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(this))
	{
		SaveSubsystem->RegisterSavedByOther(*this);
	}
}

void ARafOutpost::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The parts are in the outpost's level, so in a streamed level they'd come back with it and BeginPlay would spawn
	// a second set. Their mounts go too, renamed so the next set can have their names before garbage collection runs.
	if (HasAuthority() && (EndPlayReason == EEndPlayReason::Destroyed || EndPlayReason == EEndPlayReason::RemovedFromWorld))
	{
		for (ARafOutpostPart* const Part : Parts)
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

	if (URafSaveSubsystem* const SaveSubsystem = (HasAuthority() && bPlanned) ? URafSaveSubsystem::Get(this) : nullptr)
	{
		SaveSubsystem->UnregisterSavedByOther(*this);
	}

	Super::EndPlay(EndPlayReason);
}

void ARafOutpost::SpawnPart(UClass* Class, FName MountName, const FTransform& Transform)
{
	// the outpost owns it, so it's relevant wherever the outpost is
	FActorSpawnParameters Parameters;
	Parameters.Owner = this;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARafOutpostPart* const Part = GetWorld()->SpawnActor<ARafOutpostPart>(Class, Transform * GetActorTransform(), Parameters);
	if (!Part)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: couldn't spawn %s on %s."), *GetName(), *GetNameSafe(Class), *MountName.ToString());
		return;
	}

	// A mount of its own, since the outpost's saved state names a part's after its mount. It replicates, so clients
	// have it to attach the part to. It stays at the root, so the part's place relative to it is its place on the grid.
	// Static, as the part's root is; its mobility replicates with it.
	USceneComponent* const Mount = NewObject<USceneComponent>(this, MountName);
	Mount->SetMobility(EComponentMobility::Static);
	Mount->SetupAttachment(Root);
	Mount->SetIsReplicated(true);
	Mount->RegisterComponent();
	Part->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
	Parts.Add(Part);
}

#if WITH_EDITOR
EDataValidationResult ARafOutpost::IsDataValid(FDataValidationContext& Context) const
{
	const FRafPlacedLayout Placed = PlaceLayout();
	for (const FText& Error : Placed.Errors)
	{
		Context.AddError(Error);
	}
	for (const FText& Warning : Placed.Warnings)
	{
		Context.AddWarning(Warning);
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Placed.Errors.IsEmpty() ? EDataValidationResult::Valid : EDataValidationResult::Invalid);
}
#endif

#undef LOCTEXT_NAMESPACE
