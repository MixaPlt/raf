#include "RafWorldGenerator.h"
#include "RafBiomeLibrary.h"
#include "RafBiomeSubsystem.h"
#include "RafSaveSubsystem.h"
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
	}

	// on a client this waits for the seed, unless it arrived before play started
	StartGenerating();
}

void ARafWorldGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Chunks.Clear();
	Field.Reset();
	Recipe = FRafWorldRecipe();
	Surfaces.Reset();
	if (URafBiomeSubsystem* const Biomes = URafBiomeSubsystem::Get(this))
	{
		Biomes->SetFields(nullptr, nullptr, FRafBiomeAssets(), 0);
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
	}
	else if (!HasAuthority())
	{
		UE_LOG(LogRaf, Log, TEXT("%s: received world seed %d."), *GetName(), Seed);
	}

	Recipe = FRafWorldRecipe(Seed, Terrain, Grid);
	Field = MakeShared<const FRafTerrainField>(Recipe);
	// only the seed replicates, so the log is where two machines' recipes can be compared
	UE_LOG(LogRaf, Log, TEXT("%s %s: terrain recipe %08X (generator version %d)."), RafWorld::MachineTag(GetWorld()), *GetName(), Recipe.GetHash(), FRafWorldRecipe::GeneratorVersion);
	BuildBiomes();
	StreamingCountdown = 0.0f;
	GenerationStartTime = FPlatformTime::Seconds();
	bReportedFirstArea = false;
}

void ARafWorldGenerator::BuildBiomes()
{
	FRafBiomeAssets Assets;
	Surfaces.Build(BiomeLibrary, Seed, TerrainMaterial, *this, Assets);

	if (const TSharedPtr<const FRafBiomeField> BiomeField = Surfaces.GetField())
	{
		UE_LOG(LogRaf, Log, TEXT("%s %s: biomes from %s: %d depth zones, %d biomes, %d surfaces, sea level at %.0f m."),
			RafWorld::MachineTag(GetWorld()), *GetName(), *BiomeLibrary->GetName(), BiomeField->GetNumZones(), BiomeField->GetNumBiomes(),
			BiomeField->GetNumSurfaces(), BiomeField->GetSeaLevel() / 100.0);
	}

	if (URafBiomeSubsystem* const Biomes = URafBiomeSubsystem::Get(this))
	{
		Biomes->SetFields(Field, Surfaces.GetField(), Assets, Grid.CellSize);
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

	BuildBiomes();
	RepaintChunks();
	return FString::Printf(TEXT("%s: compiled %s again and repainted the terrain. Warnings, if any, are in LogRaf."), *GetName(), *BiomeLibrary->GetName());
}

void ARafWorldGenerator::RepaintChunks()
{
	if (!Field.IsValid() || !Surfaces.GetField().IsValid())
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
		// raf.Biomes.View repaints the chunks this machine has, and new ones are painted with it too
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
	Context.Biomes = Surfaces.GetField();
	Context.View = Surfaces.GetView();
	Context.PaintVersion = Surfaces.GetVersion();
	Context.Material = Surfaces.GetMaterial(TerrainMaterial);
	return Context;
}
