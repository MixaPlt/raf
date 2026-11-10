#include "RafWorldGenerator.h"
#include "RafBiomeLibrary.h"
#include "RafBiomeSubsystem.h"
#include "RafSaveSubsystem.h"
#include "RafTerrainMesher.h"
#include "RafVehicle.h"
#include "Raf.h"
#include "Async/ParallelFor.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/DateTime.h"
#include "Net/UnrealNetwork.h"

namespace RafWorld
{
	TAutoConsoleVariable<bool> CVarDebugWorld(
		TEXT("raf.World.Debug"),
		false,
		TEXT("Draws the terrain chunks this machine has: green shown, cyan far, blue collision only, yellow building. Lists the seed and chunk counts on screen."));

	TAutoConsoleVariable<bool> CVarDebugCaves(
		TEXT("raf.World.DebugCaves"),
		false,
		TEXT("Draws orange points just inside the cave walls within 150 m of the local player's view, in every direction, so the tunnels and hollow cells show through the rock. They're found again each time the view moves 40 m."));

	/** How far from the local player's view raf.World.DebugCaves draws the caves */
	constexpr double CaveDebugRadius = 15000.0;

	/** Spacing of the points raf.World.DebugCaves tests */
	constexpr double CaveDebugStep = 600.0;

	/** How far the view moves before raf.World.DebugCaves finds its points again */
	constexpr double CaveDebugRefresh = 4000.0;

	TAutoConsoleVariable<int32> CVarWorldSeed(
		TEXT("raf.World.Seed"),
		0,
		TEXT("Seed the server uses for the next world it starts, instead of the world generator's Fixed Seed or a random one. 0 means no override."));

	/** Returns "[host]" or "[client]", so the screen and log show which machine reported */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}
}

const FName ARafWorldGenerator::SurfaceTableParameterName(TEXT("SurfaceTable"));
const FName ARafWorldGenerator::SurfaceTableWidthParameterName(TEXT("SurfaceTableWidth"));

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
		for (TActorIterator<ARafWorldGenerator> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

FIntVector ARafWorldGenerator::GetChunkAt(const FVector& Location, bool bFar) const
{
	const double Size = (ActiveChunkSize > 0 ? ActiveChunkSize : FMath::Max(ChunkSize, 1)) * (bFar ? FarScale : 1);
	return FIntVector(FMath::FloorToInt32(Location.X / Size), FMath::FloorToInt32(Location.Y / Size), FMath::FloorToInt32(Location.Z / Size));
}

FVector ARafWorldGenerator::GetChunkOrigin(const FIntVector& Key, bool bFar) const
{
	const double Size = GetChunkWidth(bFar);
	return FVector(Key.X * Size, Key.Y * Size, Key.Z * Size);
}

FRafTerrainChunkLayout ARafWorldGenerator::GetChunkLayout(bool bFar) const
{
	const int32 Scale = bFar ? FarScale : 1;
	FRafTerrainChunkLayout Layout;
	Layout.ChunkSize = ActiveChunkSize * Scale;
	Layout.CellSize = ActiveCellSize * Scale;
	Layout.CaveStep = FMath::RoundToInt32(FRafTerrainField::CaveGridStep) * Scale;
	// far chunks are painted as finely as near ones, so the biomes' surface patterns keep their scale
	Layout.PaintCellSize = ActiveCellSize;
	// one of its own cells: about the most a far chunk's surface strays from a near chunk's along the face they share
	Layout.SkirtLength = bFar ? Layout.CellSize : 0;
	Layout.bFlatShading = bFlatShading;
	return Layout;
}

FIntVector ARafWorldGenerator::GetBlockOf(const FIntVector& NearChunk)
{
	// rounding down, also below zero
	const auto Divide = [](int32 Value) { return Value >= 0 ? Value / FarScale : -((FarScale - 1 - Value) / FarScale); };
	return FIntVector(Divide(NearChunk.X), Divide(NearChunk.Y), Divide(NearChunk.Z));
}

ARafWorldGenerator::FNearChunksOfBlock ARafWorldGenerator::GetNearChunksOf(const FIntVector& Block)
{
	FNearChunksOfBlock NearChunks;
	for (int32 Z = 0; Z < FarScale; ++Z)
	{
		for (int32 Y = 0; Y < FarScale; ++Y)
		{
			for (int32 X = 0; X < FarScale; ++X)
			{
				NearChunks.Add(FIntVector(Block.X * FarScale + X, Block.Y * FarScale + Y, Block.Z * FarScale + Z));
			}
		}
	}
	return NearChunks;
}

void ARafWorldGenerator::BeginPlay()
{
	Super::BeginPlay();

	ActiveCellSize = FMath::Max(CellSize, 1);
	ActiveChunkSize = FMath::Max(ChunkSize / ActiveCellSize, 1) * ActiveCellSize;
	if (ActiveChunkSize != ChunkSize)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: Chunk Size %d isn't a multiple of Cell Size %d, so chunks are %d cm wide."), *GetName(), ChunkSize, ActiveCellSize, ActiveChunkSize);
	}
	if (UsesFarChunks())
	{
		UE_LOG(LogRaf, Log, TEXT("%s: near chunks %.1f m wide within %.0f m, and far chunks %.1f m wide with %.1f m cells out to %.0f m."),
			*GetName(), ActiveChunkSize / 100.0, DetailRadius / 100.0, GetChunkWidth(true) / 100.0, ActiveCellSize * FarScale / 100.0, GenerationRadius / 100.0);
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
	ClearChunks();
	Field.Reset();
	BiomeField.Reset();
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
		ClearChunks();
	}
	else if (!HasAuthority())
	{
		UE_LOG(LogRaf, Log, TEXT("%s: received world seed %d."), *GetName(), Seed);
	}

	Field = MakeShared<const FRafTerrainField>(Terrain, Seed);
	BuildBiomes();
	StreamingCountdown = 0.0f;
	GenerationStartTime = FPlatformTime::Seconds();
	bReportedFirstArea = false;
}

void ARafWorldGenerator::BuildBiomes()
{
	BiomeField.Reset();
	FRafBiomeAssets Assets;

	if (BiomeLibrary && Field.IsValid())
	{
		BiomeField = MakeShared<const FRafBiomeField>(*BiomeLibrary, Seed, Assets);

		// one float pixel per column and row, read point by point, never filtered or compressed
		const int32 Width = BiomeField->GetTableWidth();
		const TArray<FLinearColor>& Pixels = BiomeField->GetTable();
		SurfaceTable = UTexture2D::CreateTransient(Width, FRafBiomeField::TableRows, PF_A32B32G32R32F);
		if (SurfaceTable)
		{
			SurfaceTable->SRGB = false;
			SurfaceTable->Filter = TF_Nearest;
			SurfaceTable->AddressX = TA_Clamp;
			SurfaceTable->AddressY = TA_Clamp;
			FTexture2DMipMap& Mip = SurfaceTable->GetPlatformData()->Mips[0];
			void* const Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memcpy(Data, Pixels.GetData(), Pixels.Num() * sizeof(FLinearColor));
			Mip.BulkData.Unlock();
			SurfaceTable->UpdateResource();
		}

		if (!TerrainMaterial)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: Biome Library is set but Terrain Material isn't, so the terrain shows the engine's default material instead of its surfaces. Use M_Terrain."), *GetName());
		}
		else
		{
			UTexture* ExistingTable = nullptr;
			if (!TerrainMaterial->GetTextureParameterValue(FHashedMaterialParameterInfo(SurfaceTableParameterName), ExistingTable))
			{
				UE_LOG(LogRaf, Warning, TEXT("%s: Terrain Material %s has no %s texture parameter, so it can't show the biomes' surfaces. Use M_Terrain."),
					*GetName(), *TerrainMaterial->GetName(), *SurfaceTableParameterName.ToString());
			}

			if (!TerrainMaterialInstance || TerrainMaterialInstance->Parent != TerrainMaterial)
			{
				TerrainMaterialInstance = UMaterialInstanceDynamic::Create(TerrainMaterial, this);
			}
			TerrainMaterialInstance->SetTextureParameterValue(SurfaceTableParameterName, SurfaceTable);
			TerrainMaterialInstance->SetScalarParameterValue(SurfaceTableWidthParameterName, static_cast<float>(Width));
		}

		UE_LOG(LogRaf, Log, TEXT("%s %s: biomes from %s: %d depth zones, %d biomes, %d surfaces, sea level at %.0f m."),
			RafWorld::MachineTag(GetWorld()), *GetName(), *BiomeLibrary->GetName(), BiomeField->GetNumZones(), BiomeField->GetNumBiomes(),
			BiomeField->GetNumSurfaces(), BiomeField->GetSeaLevel() / 100.0);
	}

	++PaintVersion;

	if (URafBiomeSubsystem* const Biomes = URafBiomeSubsystem::Get(this))
	{
		Biomes->SetFields(Field, BiomeField, Assets, ActiveCellSize);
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

UMaterialInterface* ARafWorldGenerator::GetChunkMaterial() const
{
	if (TerrainMaterialInstance)
	{
		return TerrainMaterialInstance;
	}
	return TerrainMaterial;
}

void ARafWorldGenerator::RepaintChunks()
{
	if (!Field.IsValid() || !BiomeField.IsValid())
	{
		return;
	}

	const double StartTime = FPlatformTime::Seconds();
	UMaterialInterface* const Material = GetChunkMaterial();

	const FRafTerrainChunkLayout Layouts[2] = { GetChunkLayout(false), GetChunkLayout(true) };
	TArray<UDynamicMeshComponent*> Components;
	TArray<UE::Geometry::FDynamicMesh3*> Meshes;
	TArray<FVector> Origins;
	TArray<const FRafTerrainChunkLayout*> MeshLayouts;
	for (const bool bFar : { false, true })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetChunks(bFar))
		{
			UDynamicMeshComponent* const Component = Pair.Value.Component.Get();
			UE::Geometry::FDynamicMesh3* const Mesh = Component ? Component->GetMesh() : nullptr;
			if (Mesh)
			{
				Components.Add(Component);
				Meshes.Add(Mesh);
				Origins.Add(GetChunkOrigin(Pair.Key, bFar));
				MeshLayouts.Add(&Layouts[bFar ? 1 : 0]);
			}
		}
	}

	// Each chunk's paint depends only on its own mesh and the fields, so they're painted in parallel. Only the paint
	// overlays change, so the render proxy is rebuilt but the collision isn't.
	const TSharedRef<const FRafTerrainField> TerrainField = Field.ToSharedRef();
	const TSharedRef<const FRafBiomeField> Biomes = BiomeField.ToSharedRef();
	const ERafBiomeView View = PaintView;
	ParallelFor(Meshes.Num(), [&Meshes, &Origins, &MeshLayouts, &TerrainField, &Biomes, View](int32 Index)
	{
		RafTerrainMesher::PaintChunk(*TerrainField, *Biomes, View, Origins[Index], *MeshLayouts[Index], *Meshes[Index]);
	});

	for (UDynamicMeshComponent* const Component : Components)
	{
		if (Material && Component->GetMaterial(0) != Material)
		{
			Component->SetMaterial(0, Material);
		}
		Component->NotifyMeshUpdated();
	}

	UE_LOG(LogRaf, Log, TEXT("%s %s: repainted %d chunks in %.0f ms."),
		RafWorld::MachineTag(GetWorld()), *GetName(), Components.Num(), (FPlatformTime::Seconds() - StartTime) * 1000.0);
}

void ARafWorldGenerator::ClearChunks()
{
	for (const bool bFar : { false, true })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetChunks(bFar))
		{
			if (UDynamicMeshComponent* const Component = Pair.Value.Component.Get())
			{
				DestroyChunkComponent(Component);
			}
		}
	}

	// running builds hold their own reference to the field, so they finish safely and their results are dropped
	Chunks.Empty();
	FarChunks.Empty();
	Blocks.Empty();
	Queue.Reset();
	QueueIndex = 0;
	BuildingCount = 0;
}

void ARafWorldGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Field.IsValid())
	{
		// raf.Biomes.View repaints the chunks this machine has, and new ones are painted with it too
		const ERafBiomeView RequestedView = URafBiomeSubsystem::GetRequestedView();
		if (BiomeField.IsValid() && RequestedView != PaintView)
		{
			PaintView = RequestedView;
			++PaintVersion;
			RepaintChunks();
		}

		AddFinishedChunks();

		StreamingCountdown -= DeltaSeconds;
		if (StreamingCountdown <= 0.0f)
		{
			StreamingCountdown = StreamingInterval;
			UpdateStreaming();
		}

		LaunchQueuedChunks();
	}

	if (RafWorld::CVarDebugWorld.GetValueOnGameThread())
	{
		DrawDebug();
	}
	if (RafWorld::CVarDebugCaves.GetValueOnGameThread())
	{
		DrawCaveDebug();
	}
}

void ARafWorldGenerator::GatherSources(TArray<FSource>& OutSources) const
{
	const UWorld* const World = GetWorld();
	const bool bServer = HasAuthority();

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* const PlayerController = It->Get();
		if (!PlayerController)
		{
			continue;
		}

		// a client only has its own controllers; the server simulates every other player too, so it needs their ground
		const bool bLocal = PlayerController->IsLocalController();
		if (!bLocal && !bServer)
		{
			continue;
		}

		FVector Location;
		if (const APawn* const Pawn = PlayerController->GetPawn())
		{
			Location = Pawn->GetActorLocation();
		}
		else if (bLocal || PlayerController->IsInState(NAME_Spectating))
		{
			// spectating, as in raf.Debug.Noclip, or waiting to spawn: generate around the view instead. The server has a
			// remote spectator's view from its client, so there's ground wherever the player takes a character back
			FRotator Rotation;
			PlayerController->GetPlayerViewPoint(Location, Rotation);
		}
		else
		{
			continue;
		}

		OutSources.Add({ Location, bLocal ? GenerationRadius : CollisionRadius, bLocal });
	}

	// every machine simulates vehicle physics, so each keeps ground under every vehicle it has
	for (TActorIterator<ARafVehicle> It(World); It; ++It)
	{
		OutSources.Add({ It->GetActorLocation(), CollisionRadius, false });
	}
}

void ARafWorldGenerator::UpdateStreaming()
{
	Sources.Reset();
	GatherSources(Sources);

	struct FWanted
	{
		double Distance = TNumericLimits<double>::Max();
		bool bLoad = false;
		bool bVisible = false;
	};
	TMap<FIntVector, FWanted> Wanted;

	struct FWantedBlock
	{
		double Distance = TNumericLimits<double>::Max();
		bool bLoad = false;
		bool bNear = false;
	};
	TMap<FIntVector, FWantedBlock> WantedBlocks;

	const bool bFarChunks = UsesFarChunks();
	for (const FSource& Source : Sources)
	{
		if (bFarChunks && Source.bVisible)
		{
			// what a local player sees: blocks out to Generation Radius, and the near ones within Detail Radius
			const double KeepRadius = GenerationRadius + UnloadMargin;
			const FIntVector Center = GetChunkAt(Source.Location, true);
			const int32 Reach = FMath::CeilToInt32(KeepRadius / GetChunkWidth(true));
			for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
			{
				for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
				{
					for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
					{
						const FIntVector Key = Center + FIntVector(OffsetX, OffsetY, OffsetZ);
						const double Distance = GetDistanceToChunk(Source.Location, Key, true);
						if (Distance > KeepRadius)
						{
							continue;
						}

						FWantedBlock& Entry = WantedBlocks.FindOrAdd(Key);
						Entry.Distance = FMath::Min(Entry.Distance, Distance);
						Entry.bLoad |= Distance <= GenerationRadius;
						// a near block turns back to far only past the margin, so moving back and forth doesn't swap it
						const FBlock* const Existing = Blocks.Find(Key);
						Entry.bNear |= Distance <= DetailRadius || (Existing && Existing->bNear && Distance <= DetailRadius + UnloadMargin);
					}
				}
			}
			continue;
		}

		// a sphere: the world has no top or bottom, so what's above and below counts as much as what's around
		const double KeepRadius = Source.Radius + UnloadMargin;
		const FIntVector Center = GetChunkAt(Source.Location);
		const int32 Reach = FMath::CeilToInt32(KeepRadius / ActiveChunkSize);
		for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
		{
			for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
			{
				for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
				{
					const FIntVector Key = Center + FIntVector(OffsetX, OffsetY, OffsetZ);
					const double Distance = GetDistanceToChunk(Source.Location, Key);
					if (Distance > KeepRadius)
					{
						continue;
					}

					FWanted& Entry = Wanted.FindOrAdd(Key);
					Entry.Distance = FMath::Min(Entry.Distance, Distance);
					// new chunks load within the radius, and existing ones stay until they're past the margin
					Entry.bLoad |= Distance <= Source.Radius;
					Entry.bVisible |= Source.bVisible;
				}
			}
		}
	}

	// blocks nobody sees any more show nothing; their chunks go below unless something else needs them
	TArray<FIntVector> GoneBlocks;
	for (const TPair<FIntVector, FBlock>& Pair : Blocks)
	{
		if (!WantedBlocks.Contains(Pair.Key))
		{
			GoneBlocks.Add(Pair.Key);
		}
	}
	for (const FIntVector& Key : GoneBlocks)
	{
		ShowBlock(Key, EBlockShown::Nothing);
		Blocks.Remove(Key);
	}

	// a near block needs all its near chunks
	for (const TPair<FIntVector, FWantedBlock>& Pair : WantedBlocks)
	{
		FBlock& Block = Blocks.FindOrAdd(Pair.Key);
		Block.bNear = Pair.Value.bNear;
		if (Block.bNear)
		{
			for (const FIntVector& Key : GetNearChunksOf(Pair.Key))
			{
				FWanted& Entry = Wanted.FindOrAdd(Key);
				Entry.Distance = FMath::Min(Entry.Distance, GetDistanceToNearestSource(Key, false));
				Entry.bLoad = true;
				Entry.bVisible = true;
			}
		}
	}

	// remove the near chunks nobody needs any more, and without far chunks show or hide the rest
	TArray<FIntVector> Unwanted;
	for (TPair<FIntVector, FChunk>& Pair : Chunks)
	{
		const FWanted* const Entry = Wanted.Find(Pair.Key);
		if (!Entry)
		{
			// a block that shows its near chunks keeps them until its far chunk is ready to take over
			const FBlock* const Block = Blocks.Find(GetBlockOf(Pair.Key));
			if (!Block || Block->Shown != EBlockShown::Near)
			{
				Unwanted.Add(Pair.Key);
			}
			continue;
		}

		FChunk& Chunk = Pair.Value;
		Chunk.bDiscard = false;
		if (!bFarChunks)
		{
			SetChunkVisible(Chunk, Entry->bVisible);
		}
	}
	for (const FIntVector& Key : Unwanted)
	{
		RemoveChunk(Key, false);
	}

	// a far chunk is needed while its block is far, and kept while it shows until the block's near chunks are ready
	TArray<FIntVector> UnwantedFar;
	for (TPair<FIntVector, FChunk>& Pair : FarChunks)
	{
		const FWantedBlock* const Entry = WantedBlocks.Find(Pair.Key);
		const FBlock* const Block = Blocks.Find(Pair.Key);
		if (Entry && !Entry->bNear)
		{
			Pair.Value.bDiscard = false;
		}
		else if (!Block || Block->Shown != EBlockShown::Far)
		{
			UnwantedFar.Add(Pair.Key);
		}
	}
	for (const FIntVector& Key : UnwantedFar)
	{
		RemoveChunk(Key, true);
	}

	for (TPair<FIntVector, FBlock>& Pair : Blocks)
	{
		ResolveBlock(Pair.Key, Pair.Value);
	}

	// queue the missing chunks, nearest first
	TArray<TPair<double, FQueuedChunk>> Missing;
	for (const TPair<FIntVector, FWanted>& Pair : Wanted)
	{
		if (Pair.Value.bLoad && !Chunks.Contains(Pair.Key))
		{
			Missing.Emplace(Pair.Value.Distance, FQueuedChunk{ Pair.Key, Pair.Value.bVisible, false });
		}
	}
	for (const TPair<FIntVector, FWantedBlock>& Pair : WantedBlocks)
	{
		if (!Pair.Value.bNear && Pair.Value.bLoad && !FarChunks.Contains(Pair.Key))
		{
			Missing.Emplace(Pair.Value.Distance, FQueuedChunk{ Pair.Key, true, true });
		}
	}
	Missing.Sort([](const TPair<double, FQueuedChunk>& A, const TPair<double, FQueuedChunk>& B) { return A.Key < B.Key; });

	Queue.Reset();
	QueueIndex = 0;
	for (const TPair<double, FQueuedChunk>& Entry : Missing)
	{
		Queue.Add(Entry.Value);
	}
}

void ARafWorldGenerator::LaunchQueuedChunks()
{
	while (BuildingCount < MaxBuildingChunks && QueueIndex < Queue.Num())
	{
		const FQueuedChunk Queued = Queue[QueueIndex++];
		TMap<FIntVector, FChunk>& Map = GetChunks(Queued.bFar);
		if (Map.Contains(Queued.Key))
		{
			continue;
		}

		FChunk& Chunk = Map.Add(Queued.Key);
		Chunk.bVisible = Queued.bVisible;
		Chunk.bBuilding = true;
		++BuildingCount;

		Chunk.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION,
			[TerrainField = Field, Biomes = BiomeField, View = PaintView, Version = PaintVersion, Key = Queued.Key, Layout = GetChunkLayout(Queued.bFar)]() -> TSharedPtr<FRafTerrainChunkMesh>
			{
				const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = RafTerrainMesher::BuildChunk(*TerrainField, Biomes.Get(), View, Key, Layout);
				ChunkMesh->PaintVersion = Version;
				return ChunkMesh;
			},
			UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}

void ARafWorldGenerator::AddFinishedChunks()
{
	struct FFinished
	{
		FIntVector Key = FIntVector::ZeroValue;
		bool bFar = false;
		double Distance = 0.0;
	};
	TArray<FFinished> Finished;
	for (const bool bFar : { false, true })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetChunks(bFar))
		{
			if (Pair.Value.bBuilding && Pair.Value.Task.IsCompleted())
			{
				Finished.Add({ Pair.Key, bFar, GetDistanceToNearestSource(Pair.Key, bFar) });
			}
		}
	}
	if (Finished.IsEmpty())
	{
		return;
	}

	// nearest first, so the ground under the players appears before the far edge
	Finished.Sort([](const FFinished& A, const FFinished& B) { return A.Distance < B.Distance; });

	const bool bFarChunks = UsesFarChunks();
	int32 AddedCount = 0;
	for (const FFinished& Entry : Finished)
	{
		const FIntVector Key = Entry.Key;
		TMap<FIntVector, FChunk>& Map = GetChunks(Entry.bFar);
		FChunk* Chunk = &Map.FindChecked(Key);
		if (!Chunk->bDiscard && AddedCount >= MaxChunksAddedPerFrame)
		{
			// the rest wait for the next frame
			continue;
		}

		const TSharedPtr<FRafTerrainChunkMesh> ChunkMesh = Chunk->Task.GetResult();
		Chunk->Task = {};
		Chunk->bBuilding = false;
		--BuildingCount;

		if (Chunk->bDiscard || !ChunkMesh.IsValid())
		{
			Map.Remove(Key);
			continue;
		}

		++BuiltCount;
		FarBuiltCount += Entry.bFar ? 1 : 0;
		TotalBuildSeconds += ChunkMesh->BuildSeconds;
		Chunk->Hash = ChunkMesh->Hash;
		Chunk->TriangleCount = ChunkMesh->Mesh.TriangleCount();
		if (Chunk->TriangleCount > 0)
		{
			++MeshedCount;
			MeshedBuildSeconds += ChunkMesh->BuildSeconds;
		}

		if (ChunkMesh->RejectedTriangleCount > 0 && !bReportedRejectedTriangles)
		{
			bReportedRejectedTriangles = true;
			UE_LOG(LogRaf, Warning, TEXT("%s: %schunk (%d, %d, %d) dropped %d triangles that would have given an edge more than two faces, leaving small holes. Later chunks don't report this again."),
				*GetName(), Entry.bFar ? TEXT("far ") : TEXT(""), Key.X, Key.Y, Key.Z, ChunkMesh->RejectedTriangleCount);
		}

		if (Chunk->TriangleCount > 0 && BiomeField.IsValid() && ChunkMesh->PaintVersion != PaintVersion)
		{
			// the biomes or the view changed while the chunk was building
			RafTerrainMesher::PaintChunk(*Field, *BiomeField, PaintView, ChunkMesh->Origin, GetChunkLayout(Entry.bFar), ChunkMesh->Mesh);
			ChunkMesh->PaintVersion = PaintVersion;
		}

		// With far chunks, the chunk's block decides whether it shows, now that the chunk is ready. A near chunk outside
		// every block is only there to collide with.
		if (bFarChunks)
		{
			const FIntVector BlockKey = Entry.bFar ? Key : GetBlockOf(Key);
			if (FBlock* const Block = Blocks.Find(BlockKey))
			{
				ResolveBlock(BlockKey, *Block);

				// resolving drops the far chunk of a block that shows its near chunks
				Chunk = Map.Find(Key);
				if (!Chunk)
				{
					continue;
				}
			}
			else
			{
				Chunk->bVisible = false;
			}
		}

		if (Chunk->TriangleCount > 0)
		{
			const UE::Geometry::FAxisAlignedBox3d MeshBounds = ChunkMesh->Mesh.GetBounds();
			Chunk->Bounds = FBox(ChunkMesh->Origin + MeshBounds.Min, ChunkMesh->Origin + MeshBounds.Max);
			Chunk->Component = CreateChunkComponent(*ChunkMesh, Chunk->bVisible, Entry.bFar);
			++AddedCount;
		}
	}

	if (!bReportedFirstArea && BuildingCount == 0 && QueueIndex >= Queue.Num() && BuiltCount > 0)
	{
		bReportedFirstArea = true;
		const int32 EmptyCount = BuiltCount - MeshedCount;
		UE_LOG(LogRaf, Log, TEXT("%s %s: the terrain around the players is ready: %d chunks, %d of them far, in %.1f s. On worker threads, the %d with terrain took %.1f ms each, and the %d empty ones %.2f ms each."),
			RafWorld::MachineTag(GetWorld()), *GetName(), BuiltCount, FarBuiltCount, FPlatformTime::Seconds() - GenerationStartTime,
			MeshedCount, MeshedCount > 0 ? MeshedBuildSeconds * 1000.0 / MeshedCount : 0.0,
			EmptyCount, EmptyCount > 0 ? (TotalBuildSeconds - MeshedBuildSeconds) * 1000.0 / EmptyCount : 0.0);
	}
}

FName ARafWorldGenerator::GetChunkComponentName(const FIntVector& Chunk, bool bFar)
{
	return FName(*FString::Printf(TEXT("%s_%d_%d_%d"), bFar ? TEXT("TerrainFarChunk") : TEXT("TerrainChunk"), Chunk.X, Chunk.Y, Chunk.Z));
}

UDynamicMeshComponent* ARafWorldGenerator::CreateChunkComponent(FRafTerrainChunkMesh& ChunkMesh, bool bVisible, bool bFar)
{
	// Every machine gives a near chunk the same name and makes it addressable by that name, so a reference to it, such as
	// a character's ground in a movement correction, arrives as the receiving machine's own copy. A machine that hasn't
	// built that chunk yet leaves the reference empty until it has, as it does for level objects that aren't loaded.
	// Nothing refers to far chunks, which are only drawn.
	const FName ComponentName = GetChunkComponentName(ChunkMesh.Chunk, bFar);
	if (UObject* const Leftover = FindObjectFast<UObject>(this, ComponentName))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: %s still existed when its chunk was added again, so it was renamed out of the way."), *GetName(), *ComponentName.ToString());
		Leftover->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	}
	UDynamicMeshComponent* const Component = NewObject<UDynamicMeshComponent>(this, ComponentName, RF_Transient);
	if (!bFar)
	{
		Component->SetNetAddressable();
	}

	// Static: the terrain never moves, and character movement treats static ground as an absolute base, so no player
	// ever replicates a reference to this component, which exists only on this machine
	Component->SetMobility(EComponentMobility::Static);
	Component->SetUsingAbsoluteLocation(true);
	Component->SetUsingAbsoluteRotation(true);
	Component->SetUsingAbsoluteScale(true);
	Component->SetupAttachment(Root);
	Component->SetRelativeLocation_Direct(ChunkMesh.Origin);

	Component->SetMeshDrawPath(EDynamicMeshDrawPath::StaticDraw);
	Component->SetTangentsType(EDynamicMeshComponentTangentsMode::NoTangents);
	Component->SetCanEverAffectNavigation(false);
	Component->SetVisibility(bVisible);
	if (UMaterialInterface* const Material = GetChunkMaterial())
	{
		Component->SetMaterial(0, Material);
	}

	if (bFar)
	{
		// Far chunks are always past Detail Radius, where nothing stands on them or traces against them, so they skip
		// collision and its cooking
		Component->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Component->SetDeferredCollisionUpdatesEnabled(true, false);
	}
	else
	{
		Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Component->bUseAsyncCooking = true;
		Component->SetComplexAsSimpleCollisionEnabled(true, false);
	}

	Component->SetMesh(MoveTemp(ChunkMesh.Mesh));
	Component->RegisterComponent();
	return Component;
}

void ARafWorldGenerator::RemoveChunk(const FIntVector& Key, bool bFar)
{
	TMap<FIntVector, FChunk>& Map = GetChunks(bFar);
	FChunk* const Chunk = Map.Find(Key);
	if (!Chunk)
	{
		return;
	}

	if (Chunk->bBuilding)
	{
		Chunk->bDiscard = true;
		return;
	}

	if (UDynamicMeshComponent* const Component = Chunk->Component.Get())
	{
		DestroyChunkComponent(Component);
	}
	Map.Remove(Key);
}

void ARafWorldGenerator::ResolveBlock(const FIntVector& Key, FBlock& Block)
{
	const FChunk* const Far = FarChunks.Find(Key);
	const bool bFarReady = Far && !Far->bBuilding;
	bool bNearReady = true;
	for (const FIntVector& NearKey : GetNearChunksOf(Key))
	{
		const FChunk* const Near = Chunks.Find(NearKey);
		bNearReady = bNearReady && Near && !Near->bBuilding;
	}

	// switch only once the other side is ready, so the block never shows a hole
	if (Block.bNear && Block.Shown != EBlockShown::Near && (bNearReady || Block.Shown == EBlockShown::Nothing))
	{
		Block.Shown = EBlockShown::Near;
	}
	else if (!Block.bNear && Block.Shown != EBlockShown::Far && bFarReady)
	{
		Block.Shown = EBlockShown::Far;
	}

	ShowBlock(Key, Block.Shown);

	if (Block.bNear && Block.Shown == EBlockShown::Near && Far)
	{
		RemoveChunk(Key, true);
	}
}

void ARafWorldGenerator::ShowBlock(const FIntVector& Key, EBlockShown Shown)
{
	if (FChunk* const Far = FarChunks.Find(Key))
	{
		SetChunkVisible(*Far, Shown == EBlockShown::Far);
	}
	for (const FIntVector& NearKey : GetNearChunksOf(Key))
	{
		if (FChunk* const Near = Chunks.Find(NearKey))
		{
			SetChunkVisible(*Near, Shown == EBlockShown::Near);
		}
	}
}

void ARafWorldGenerator::SetChunkVisible(FChunk& Chunk, bool bVisible)
{
	if (Chunk.bVisible != bVisible)
	{
		Chunk.bVisible = bVisible;
		if (UDynamicMeshComponent* const Component = Chunk.Component.Get())
		{
			Component->SetVisibility(bVisible);
		}
	}
}

void ARafWorldGenerator::DestroyChunkComponent(UDynamicMeshComponent* Component)
{
	Component->DestroyComponent();

	// garbage collection removes the component later, so free its name now in case the chunk comes back before then
	Component->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
}

double ARafWorldGenerator::GetDistanceToChunk(const FVector& Location, const FIntVector& Key, bool bFar) const
{
	const FVector Min = GetChunkOrigin(Key, bFar);
	return FMath::Sqrt(FBox(Min, Min + FVector(GetChunkWidth(bFar))).ComputeSquaredDistanceToPoint(Location));
}

double ARafWorldGenerator::GetDistanceToNearestSource(const FIntVector& Key, bool bFar) const
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FSource& Source : Sources)
	{
		Nearest = FMath::Min(Nearest, GetDistanceToChunk(Source.Location, Key, bFar));
	}
	return Nearest;
}

void ARafWorldGenerator::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = GetWorld();
	int32 ShownCount = 0;
	int32 FarCount = 0;
	int32 CollisionOnlyCount = 0;
	int32 EmptyCount = 0;
	int32 BuildingNow = 0;
	int64 TriangleTotal = 0;

	for (const bool bFar : { false, true })
	{
		const FVector HalfSize(GetChunkWidth(bFar) * 0.5);
		for (const TPair<FIntVector, FChunk>& Pair : GetChunks(bFar))
		{
			const FChunk& Chunk = Pair.Value;
			if (Chunk.bBuilding)
			{
				++BuildingNow;

				// a chunk being built has no mesh yet, so draw its whole cube
				DrawDebugBox(World, GetChunkOrigin(Pair.Key, bFar) + HalfSize, HalfSize, FColor::Yellow);
				continue;
			}

			if (!Chunk.Component.IsValid())
			{
				++EmptyCount;
				continue;
			}

			// a hidden far chunk is on its way out, so it's still counted and drawn as far
			TriangleTotal += Chunk.TriangleCount;
			if (bFar)
			{
				++FarCount;
			}
			else if (Chunk.bVisible)
			{
				++ShownCount;
			}
			else
			{
				++CollisionOnlyCount;
			}
			DrawDebugBox(World, Chunk.Bounds.GetCenter(), Chunk.Bounds.GetExtent(), bFar ? FColor::Cyan : (Chunk.bVisible ? FColor::Green : FColor::Blue));
		}
	}

	if (GEngine)
	{
		const FString Message = Field.IsValid()
			? FString::Printf(TEXT("%s world seed %d: %d chunks shown, %d far, %d collision only, %d empty, %d building, %d queued, %lld triangles, %.1f ms per chunk with terrain, %.2f ms per empty one"),
				RafWorld::MachineTag(World), Seed, ShownCount, FarCount, CollisionOnlyCount, EmptyCount, BuildingNow, Queue.Num() - QueueIndex, TriangleTotal,
				MeshedCount > 0 ? MeshedBuildSeconds * 1000.0 / MeshedCount : 0.0,
				BuiltCount > MeshedCount ? (TotalBuildSeconds - MeshedBuildSeconds) * 1000.0 / (BuiltCount - MeshedCount) : 0.0)
			: FString::Printf(TEXT("%s world generator: waiting for the seed"), RafWorld::MachineTag(World));
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.0f, FColor::Green, Message);
	}
#endif
}

void ARafWorldGenerator::DrawCaveDebug()
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = GetWorld();
	const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	if (!Field.IsValid() || !Field->GetSettings().bCaves || !PlayerController)
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// Sampling the caves is slow, so the points are found again only for a new field or once the view has moved on
	if (CaveDebugField.Pin() != Field || FVector::Dist(ViewLocation, CaveDebugCenter) > RafWorld::CaveDebugRefresh)
	{
		CaveDebugField = Field;
		CaveDebugCenter = ViewLocation;
		CaveDebugPoints.Reset();

		const FRafTerrainSettings& Settings = Field->GetSettings();
		const double Step = RafWorld::CaveDebugStep;
		const double Radius = RafWorld::CaveDebugRadius;
		const int32 Reach = FMath::CeilToInt32(Radius / Step);
		const FVector Center = FVector(FMath::FloorToDouble(ViewLocation.X / Step), FMath::FloorToDouble(ViewLocation.Y / Step), FMath::FloorToDouble(ViewLocation.Z / Step)) * Step;
		FRafTerrainField::FCaveCells Cells;
		Field->GatherCaveCells(Center - FVector(Reach * Step), Center + FVector(Reach * Step), Cells);
		for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
		{
			for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
			{
				const double X = Center.X + OffsetX * Step;
				const double Y = Center.Y + OffsetY * Step;
				const double Ground = Field->GetGroundHeight(X, Y);

				// only the rock below where the caves begin holds caves to draw
				const double CavesTop = Ground - Settings.CaveMinDepth;
				for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
				{
					const FVector Point(X, Y, Center.Z + OffsetZ * Step);
					if (Point.Z > CavesTop || FVector::DistSquared(Point, ViewLocation) > Radius * Radius)
					{
						continue;
					}

					// only the points within a step of the walls, so a hollow cell shows its outline instead of filling the view
					const double Distance = Field->GetCaveDistance(Point, Ground, &Cells);
					if (Distance < 0.0 && Distance > -Step)
					{
						CaveDebugPoints.Add(Point);
					}
				}
			}
		}
	}

	for (const FVector& Point : CaveDebugPoints)
	{
		DrawDebugPoint(World, Point, 6.0f, FColor::Orange);
	}
#endif
}
