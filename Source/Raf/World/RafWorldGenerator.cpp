#include "RafWorldGenerator.h"
#include "RafBiomeLibrary.h"
#include "RafBiomeSubsystem.h"
#include "RafGreyboxRoom.h"
#include "RafSaveComponent.h"
#include "RafSaveSubsystem.h"
#include "RafWaterSubsystem.h"
#include "RafWorldSaveGame.h"
#include "Raf.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DateTime.h"
#include "Net/UnrealNetwork.h"

namespace RafWorld
{
	TAutoConsoleVariable<int32> CVarWorldSeed(
		TEXT("raf.World.Seed"),
		0,
		TEXT("Seed the server uses for the next world it starts, instead of the world generator's Fixed Seed or a random one. 0 means no override."));

	/** Returns "[host]" or "[client]", so the log shows which machine reported */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}
}

ARafWorldGenerator::ARafWorldGenerator()
{
	PrimaryActorTick.bCanEverTick = true;

	// every player needs the seed, wherever they are
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(1.0f);

#if WITH_EDITORONLY_DATA
	// in a World Partition level the generator must stay loaded wherever the players go
	bIsSpatiallyLoaded = false;
#endif

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	// the megastructures' states are saved with the world; the generator itself never moves
	Save = CreateDefaultSubobject<URafSaveComponent>(TEXT("Save"));
	Save->bSaveTransform = false;
	MegastructureClass = ARafGreyboxRoom::StaticClass();
}

void ARafWorldGenerator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ARafWorldGenerator, Seed);
}

ARafWorldGenerator* ARafWorldGenerator::Find(const UWorld* World)
{
	if (World)
	{
		// the first one; written without a loop, which clang rejects when it can only run once
		if (TActorIterator<ARafWorldGenerator> It(World); It)
		{
			return *It;
		}
	}
	return nullptr;
}

void ARafWorldGenerator::BeginPlay()
{
	Super::BeginPlay();

	Grid = FRafTerrainGrid(ChunkSize, CellSize, bFlatShading);
	if (Grid.ChunkSize != ChunkSize)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: Chunk Size %d isn't a multiple of Cell Size %d, so chunks are %d cm wide."), *GetName(), ChunkSize, Grid.CellSize, Grid.ChunkSize);
	}
	if (GetRadii().UsesFarChunks())
	{
		UE_LOG(LogRaf, Log, TEXT("%s: near chunks %.1f m wide within %.0f m, and far chunks %.1f m wide with %.1f m cells out to %.0f m."),
			*GetName(), Grid.ChunkSize / 100.0, DetailRadius / 100.0, Grid.GetChunkWidth(ERafTerrainLod::Far) / 100.0, Grid.CellSize * FRafTerrainGrid::FarScale / 100.0, GenerationRadius / 100.0);
	}

	for (TActorIterator<ARafWorldGenerator> It(GetWorld()); It; ++It)
	{
		if (*It != this)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: the level has another world generator, %s. Each builds its own terrain, so they overlap."), *GetName(), *It->GetName());
			break;
		}
	}

	if (HasAuthority())
	{
		FString SeedSource;
		Seed = ChooseSeed(SeedSource);
		UE_LOG(LogRaf, Log, TEXT("%s: world seed %d (%s)."), *GetName(), Seed, *SeedSource);
		ForceNetUpdate();

		// the megastructures' states are brought up to date right before every save
		if (URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(this))
		{
			GatheringWorldHandle = SaveSubsystem->OnGatheringWorld.AddUObject(this, &ARafWorldGenerator::RefreshMegastructureStates);
		}
	}

	// everything outside air volumes is water, on every machine
	if (URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this))
	{
		Water->SetWorldUnderwater(true);
	}

	// on a client this waits for the seed, unless it arrived before play started
	StartGenerating();
}

void ARafWorldGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (URafSaveSubsystem* const SaveSubsystem = GatheringWorldHandle.IsValid() ? URafSaveSubsystem::Get(this) : nullptr)
	{
		SaveSubsystem->OnGatheringWorld.Remove(GatheringWorldHandle);
	}
	GatheringWorldHandle.Reset();
	Chunks.Clear();
	Megastructures.Reset();
	Field.Reset();
	Recipe = FRafWorldRecipe();
	Surfaces.Reset();
	if (URafBiomeSubsystem* const Biomes = URafBiomeSubsystem::Get(this))
	{
		Biomes->SetFields(nullptr, FRafBiomeAssets(), 0);
	}
	if (URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this))
	{
		Water->SetWorldUnderwater(false);
	}

	Super::EndPlay(EndPlayReason);
}

void ARafWorldGenerator::OnRep_Seed()
{
	// a seed that arrives before play starts is picked up in BeginPlay
	if (HasActorBegunPlay())
	{
		StartGenerating();
	}
}

int32 ARafWorldGenerator::ChooseSeed(FString& OutSource) const
{
	// a saved world keeps its terrain, so its seed comes before every override. A new world records the seed it gets
	if (const URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(this))
	{
		const int32 SavedSeed = Saves->GetSavedSeed();
		if (SavedSeed != 0)
		{
			OutSource = TEXT("saved world");
			return SavedSeed;
		}
	}

	const int32 OverrideSeed = RafWorld::CVarWorldSeed.GetValueOnGameThread();
	if (OverrideSeed != 0)
	{
		OutSource = TEXT("raf.World.Seed");
		return OverrideSeed;
	}

	if (FixedSeed != 0)
	{
		OutSource = TEXT("Fixed Seed");
		return FixedSeed;
	}

	// positive seeds are easier to read and type, and 0 means there's no seed yet
	OutSource = TEXT("random");
	const uint32 Random = HashCombineFast(GetTypeHash(FPlatformTime::Cycles64()), GetTypeHash(FDateTime::UtcNow().GetTicks()));
	return FMath::Max(static_cast<int32>(Random & 0x7FFFFFFF), 1);
}

void ARafWorldGenerator::StartGenerating()
{
	if (Seed == 0 || (Field.IsValid() && Field->GetSeed() == Seed))
	{
		return;
	}

	if (Field.IsValid())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: the world seed changed from %d to %d during play, so the terrain is rebuilt."), *GetName(), Field->GetSeed(), Seed);
		Chunks.Clear();
		Megastructures.Reset();
	}
	else if (!HasAuthority())
	{
		UE_LOG(LogRaf, Log, TEXT("%s: received world seed %d."), *GetName(), Seed);
	}

	FRafBiomeAssets BiomeAssets;
	Recipe = FRafWorldRecipe(Seed, Terrain, Grid).WithBiomes(BiomeLibrary, BiomeAssets);
	Field = MakeShared<const FRafTerrainField>(Recipe);
	// only the seed replicates, so the log is where two machines' recipes can be compared
	const FString BiomeText = Recipe.GetBiomes().IsValid() ? FString::Printf(TEXT("biome hash %08X"), Recipe.GetBiomeHash()) : FString(TEXT("no biomes"));
	UE_LOG(LogRaf, Log, TEXT("%s %s: terrain recipe %08X, %s (generator version %d)."), RafWorld::MachineTag(GetWorld()), *GetName(), Recipe.GetHash(), *BiomeText, FRafWorldRecipe::GeneratorVersion);
	UseBiomes(BiomeAssets);
	StreamingCountdown = 0.0f;
	GenerationStartTime = FPlatformTime::Seconds();
	bReportedFirstArea = false;
}

void ARafWorldGenerator::UseBiomes(const FRafBiomeAssets& BiomeAssets)
{
	const FRafBiomeField* const BiomeField = Field->GetBiomes().Get();
	Surfaces.Build(BiomeField, TerrainMaterial, *this);

	if (BiomeField)
	{
		UE_LOG(LogRaf, Log, TEXT("%s %s: biomes from %s: %d depth zones, %d biomes, %d surfaces, sea level at %.0f m."),
			RafWorld::MachineTag(GetWorld()), *GetName(), *BiomeLibrary->GetName(), BiomeField->GetNumZones(), BiomeField->GetNumBiomes(),
			BiomeField->GetNumSurfaces(), BiomeField->GetSeaLevel() / 100.0);
	}

	if (URafBiomeSubsystem* const Biomes = URafBiomeSubsystem::Get(this))
	{
		Biomes->SetFields(Field, BiomeAssets, Grid.CellSize);
	}
}

FString ARafWorldGenerator::RebuildBiomes()
{
	if (!Field.IsValid())
	{
		return FString::Printf(TEXT("%s: there's no seed yet, so there's nothing to rebuild."), *GetName());
	}
	if (!BiomeLibrary)
	{
		return FString::Printf(TEXT("%s has no Biome Library."), *GetName());
	}

	// A new recipe and field with the playing terrain and grid, so the chunks stay. The new field's layer caches refill
	// as they're read.
	FRafBiomeAssets BiomeAssets;
	Recipe = Recipe.WithBiomes(BiomeLibrary, BiomeAssets);
	Field = MakeShared<const FRafTerrainField>(Recipe);
	UseBiomes(BiomeAssets);
	RepaintChunks();
	return FString::Printf(TEXT("%s: compiled %s again, biome hash %08X, and repainted the terrain. Warnings, if any, are in LogRaf."), *GetName(), *BiomeLibrary->GetName(), Recipe.GetBiomeHash());
}

void ARafWorldGenerator::RepaintChunks()
{
	if (!Field.IsValid() || !Field->GetBiomes().IsValid())
	{
		return;
	}

	const double StartTime = FPlatformTime::Seconds();
	const int32 RepaintedCount = Chunks.Repaint(GetChunkContext());
	UE_LOG(LogRaf, Log, TEXT("%s %s: repainted %d chunks in %.0f ms."),
		RafWorld::MachineTag(GetWorld()), *GetName(), RepaintedCount, (FPlatformTime::Seconds() - StartTime) * 1000.0);
}

void ARafWorldGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Field.IsValid())
	{
		// raf.World.BiomeView repaints the chunks this machine has, and new ones are painted with it too
		if (Surfaces.UpdateView())
		{
			RepaintChunks();
		}

		const FRafTerrainChunkContext Context = GetChunkContext();
		if (Chunks.AddFinished(Context, GetRadii().UsesFarChunks(), Sources, MaxChunksAddedPerFrame))
		{
			ReportFirstArea();
		}

		StreamingCountdown -= DeltaSeconds;
		if (StreamingCountdown <= 0.0f)
		{
			StreamingCountdown = StreamingInterval;
			UpdateStreaming();
			UpdateMegastructures();
		}

		Chunks.LaunchBuilds(Context, MaxBuildingChunks);
	}

	DebugViews.Draw(*this);
}

void ARafWorldGenerator::UpdateStreaming()
{
	const FRafTerrainRadii Radii = GetRadii();
	Sources.Reset();
	RafTerrainStreaming::GatherSources(*GetWorld(), HasAuthority(), Radii, Sources);

	FRafTerrainWants Wants;
	RafTerrainStreaming::FindWanted(Grid, Radii, Sources, [this](const FIntVector& Block) { return Chunks.IsBlockNear(Block); }, Wants);
	Chunks.Apply(Wants, Radii.UsesFarChunks());
}

void ARafWorldGenerator::UpdateMegastructures()
{
	// Only the server spawns them, and only the first generator, so there's one registry. The world save restores what
	// players changed in them before the first tick, but check anyway.
	if (!HasAuthority() || !Field.IsValid() || !MegastructureClass || Find(GetWorld()) != this)
	{
		return;
	}
	const URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(this);
	const FRafMegastructures& Plan = Field->GetCaves().GetMegastructures();
	if ((SaveSubsystem && SaveSubsystem->IsWaitingToApply()) || !Plan.IsEnabled())
	{
		return;
	}

	TArray<TSharedRef<const FRafMegastructures::FRegion>> Near;
	for (const FRafTerrainSource& Source : Sources)
	{
		if (!Plan.GetRoomsNear(Source.Location, MegastructureSpawnRadius, Near))
		{
			if (!bReportedRefusedRooms)
			{
				bReportedRefusedRooms = true;
				const FIntVector& Cells = Plan.GetRegionCells();
				UE_LOG(LogRaf, Warning, TEXT("%s %s: Megastructure Spawn Radius (%.0f m) takes in more than %lld megastructure regions of %d x %d x %d cave cells, so no room spawns. Make it smaller, or Megastructure Spacing bigger. This isn't reported again."),
					RafWorld::MachineTag(GetWorld()), *GetName(), MegastructureSpawnRadius / 100.0, FRafMegastructures::MaxRegionsAtOnce, Cells.X, Cells.Y, Cells.Z);
			}
			continue;
		}
		for (const TSharedRef<const FRafMegastructures::FRegion>& Region : Near)
		{
			GetOrSpawnMegastructure(Region->Key);
		}
	}
}

ARafMegastructure* ARafWorldGenerator::GetOrSpawnMegastructure(const FIntVector& Region)
{
	if (const TWeakObjectPtr<ARafMegastructure>* const Found = Megastructures.Find(Region); Found && Found->IsValid())
	{
		return Found->Get();
	}
	if (!HasAuthority() || !Field.IsValid() || !MegastructureClass)
	{
		return nullptr;
	}
	const TSharedRef<const FRafMegastructures::FRegion> Plan = Field->GetCaves().GetMegastructures().GetRegion(Region);
	if (!Plan->HasRoom())
	{
		return nullptr;
	}

	const FTransform Transform = Plan->Room.GetTransform();
	ARafMegastructure* const Spawned = GetWorld()->SpawnActorDeferred<ARafMegastructure>(MegastructureClass, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Spawned)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s %s: couldn't spawn %s for megastructure region (%d, %d, %d)."), RafWorld::MachineTag(GetWorld()), *GetName(), *GetNameSafe(MegastructureClass), Region.X, Region.Y, Region.Z);
		return nullptr;
	}
	Spawned->SetRegion(Region);

	// A copy of its saved state, taken before it begins play, so nothing it stores while it does can overwrite it. Its own
	// fields go in now, as the world save does for actors it spawns, so its construction and BeginPlay see them.
	const FRafMegastructureState* const Found = MegastructureStates.FindByPredicate([&Region](const FRafMegastructureState& Saved) { return Saved.Region == Region; });
	const bool bHadState = Found != nullptr;
	const FRafMegastructureState Saved = bHadState ? *Found : FRafMegastructureState();
	if (bHadState)
	{
		URafWorldSaveGame::ReadFields(*Spawned, Saved.Fields);
	}
	Spawned->FinishSpawning(Transform);
	if (!IsValid(Spawned))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s %s: %s for megastructure region (%d, %d, %d) was destroyed while it began play."), RafWorld::MachineTag(GetWorld()), *GetName(), *GetNameSafe(MegastructureClass), Region.X, Region.Y, Region.Z);
		return nullptr;
	}
	Megastructures.Add(Region, Spawned);

	// The rest of its state goes in once it has begun play, as the world save restores actors: BeginPlay sets the
	// defaults and Blueprint components and attached actors exist, then the saved fields replace them. It's still this
	// frame, so the state replicates with the spawn.
	if (bHadState)
	{
		Spawned->ReadState(Saved);
	}

	// every megastructure spawned is kept, so a loaded world brings it back, with what it holds
	if (IsValid(Spawned))
	{
		StoreMegastructureState(*Spawned);
	}

	const FVector Floor = Plan->Room.GetFloor();
	UE_LOG(LogRaf, Log, TEXT("%s %s: spawned %s for megastructure region (%d, %d, %d) at (%.0f, %.0f, %.0f), %.0f m under the ground%s."),
		RafWorld::MachineTag(GetWorld()), *GetName(), *Spawned->GetName(), Region.X, Region.Y, Region.Z, Floor.X, Floor.Y, Floor.Z,
		(Field->GetGroundHeight(Floor.X, Floor.Y) - Floor.Z) / 100.0, bHadState ? TEXT(", with its saved state") : TEXT(""));
	return IsValid(Spawned) ? Spawned : nullptr;
}

void ARafWorldGenerator::StoreMegastructureState(ARafMegastructure& Megastructure)
{
	if (!HasAuthority())
	{
		return;
	}
	const FIntVector& Region = Megastructure.GetRegion();
	FRafMegastructureState* State = MegastructureStates.FindByPredicate([&Region](const FRafMegastructureState& Saved) { return Saved.Region == Region; });
	if (!State)
	{
		State = &MegastructureStates.AddDefaulted_GetRef();
	}
	Megastructure.WriteState(*State);
}

void ARafWorldGenerator::RefreshMegastructureStates()
{
	if (!HasAuthority())
	{
		return;
	}
	for (const TPair<FIntVector, TWeakObjectPtr<ARafMegastructure>>& Pair : Megastructures)
	{
		ARafMegastructure* const Megastructure = Pair.Value.Get();
		if (IsValid(Megastructure) && !Megastructure->IsActorBeingDestroyed())
		{
			StoreMegastructureState(*Megastructure);
		}
	}
}

void ARafWorldGenerator::OnRafLoaded_Implementation()
{
	// The world save restored the states of every megastructure the world had spawned; bring them all back now, during
	// the load, so what players left inside them has a floor before it's restored. Only the first generator spawns them.
	if (!HasAuthority() || !Field.IsValid() || Find(GetWorld()) != this)
	{
		return;
	}
	TArray<FIntVector> Regions;
	for (const FRafMegastructureState& State : MegastructureStates)
	{
		Regions.Add(State.Region);
	}

	int32 BroughtBack = 0;
	TArray<FString> Missing;
	for (const FIntVector& Region : Regions)
	{
		if (GetOrSpawnMegastructure(Region))
		{
			++BroughtBack;
		}
		else
		{
			Missing.Add(FString::Printf(TEXT("(%d, %d, %d)"), Region.X, Region.Y, Region.Z));
		}
	}
	if (Regions.Num() > 0)
	{
		UE_LOG(LogRaf, Log, TEXT("%s %s: brought back %d of the %d megastructures this world had spawned."), RafWorld::MachineTag(GetWorld()), *GetName(), BroughtBack, Regions.Num());
	}
	if (Missing.Num() > 0)
	{
		// kept, not dropped, so the state comes back once the room can be spawned again
		UE_LOG(LogRaf, Warning, TEXT("%s %s: couldn't bring back the megastructures in region %s, so their saved state waits: %s"),
			RafWorld::MachineTag(GetWorld()), *GetName(), *FString::Join(Missing, TEXT(", ")),
			!MegastructureClass ? TEXT("the generator has no Megastructure Class.")
				: TEXT("the megastructure plan has no room there any more, after a change to the terrain settings or the code, or spawning failed (see above)."));
	}
}

void ARafWorldGenerator::ReportFirstArea()
{
	const FRafTerrainBuildStats& Stats = Chunks.GetStats();
	if (bReportedFirstArea || !Chunks.IsIdle() || Stats.BuiltCount == 0)
	{
		return;
	}

	bReportedFirstArea = true;
	const int32 EmptyCount = Stats.BuiltCount - Stats.MeshedCount;
	UE_LOG(LogRaf, Log, TEXT("%s %s: the terrain around the players is ready: %d chunks, %d of them far, in %.1f s. On worker threads, the %d with terrain took %.1f ms each, and the %d empty ones %.2f ms each."),
		RafWorld::MachineTag(GetWorld()), *GetName(), Stats.BuiltCount, Stats.FarBuiltCount, FPlatformTime::Seconds() - GenerationStartTime,
		Stats.MeshedCount, Stats.MeshedCount > 0 ? Stats.MeshedBuildSeconds * 1000.0 / Stats.MeshedCount : 0.0,
		EmptyCount, EmptyCount > 0 ? (Stats.TotalBuildSeconds - Stats.MeshedBuildSeconds) * 1000.0 / EmptyCount : 0.0);
}

FRafTerrainRadii ARafWorldGenerator::GetRadii() const
{
	FRafTerrainRadii Radii;
	Radii.Generation = GenerationRadius;
	Radii.Detail = DetailRadius;
	Radii.Collision = CollisionRadius;
	Radii.UnloadMargin = UnloadMargin;
	return Radii;
}

FRafTerrainChunkContext ARafWorldGenerator::GetChunkContext()
{
	FRafTerrainChunkContext Context;
	Context.Owner = this;
	Context.Root = Root;
	Context.Grid = Grid;
	Context.Field = Field;
	Context.View = Surfaces.GetView();
	Context.PaintVersion = Surfaces.GetVersion();
	Context.Material = Surfaces.GetMaterial(TerrainMaterial);
	return Context;
}
