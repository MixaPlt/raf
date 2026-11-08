#include "RafWorldGenerator.h"
#include "RafSaveSubsystem.h"
#include "RafTerrainMesher.h"
#include "RafVehicle.h"
#include "Raf.h"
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
#include "Materials/MaterialInterface.h"
#include "Misc/DateTime.h"
#include "Net/UnrealNetwork.h"

namespace RafWorld
{
	TAutoConsoleVariable<bool> CVarDebugWorld(
		TEXT("raf.World.Debug"),
		false,
		TEXT("Draws the terrain chunks this machine has: green shown, blue collision only, yellow building. Lists the seed and chunk counts on screen."));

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

FIntPoint ARafWorldGenerator::GetChunkAt(const FVector& Location) const
{
	const double Size = ActiveChunkSize > 0 ? ActiveChunkSize : FMath::Max(ChunkSize, 1);
	return FIntPoint(FMath::FloorToInt32(Location.X / Size), FMath::FloorToInt32(Location.Y / Size));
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
	StreamingCountdown = 0.0f;
	GenerationStartTime = FPlatformTime::Seconds();
	bReportedFirstArea = false;
}

void ARafWorldGenerator::ClearChunks()
{
	for (const TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		if (UDynamicMeshComponent* const Component = Pair.Value.Component.Get())
		{
			DestroyChunkComponent(Component);
		}
	}

	// running builds hold their own reference to the field, so they finish safely and their results are dropped
	Chunks.Empty();
	Queue.Reset();
	QueueIndex = 0;
	BuildingCount = 0;
}

void ARafWorldGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Field.IsValid())
	{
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
		else if (bLocal)
		{
			// spectating or waiting to spawn: generate around the view instead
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
	TMap<FIntPoint, FWanted> Wanted;

	for (const FSource& Source : Sources)
	{
		const double KeepRadius = Source.Radius + UnloadMargin;
		const FIntPoint Center = GetChunkAt(Source.Location);
		const int32 Reach = FMath::CeilToInt32(KeepRadius / ActiveChunkSize);

		for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
		{
			for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
			{
				const FIntPoint Key(Center.X + OffsetX, Center.Y + OffsetY);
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

	// remove the chunks nobody is near any more, and show or hide the rest
	TArray<FIntPoint> Unwanted;
	for (TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		const FWanted* const Entry = Wanted.Find(Pair.Key);
		if (!Entry)
		{
			Unwanted.Add(Pair.Key);
			continue;
		}

		FChunk& Chunk = Pair.Value;
		Chunk.bDiscard = false;
		if (Chunk.bVisible != Entry->bVisible)
		{
			Chunk.bVisible = Entry->bVisible;
			if (UDynamicMeshComponent* const Component = Chunk.Component.Get())
			{
				Component->SetVisibility(Chunk.bVisible);
			}
		}
	}
	for (const FIntPoint& Key : Unwanted)
	{
		RemoveChunk(Key);
	}

	// queue the missing chunks, nearest first
	TArray<TPair<double, FQueuedChunk>> Missing;
	for (const TPair<FIntPoint, FWanted>& Pair : Wanted)
	{
		if (Pair.Value.bLoad && !Chunks.Contains(Pair.Key))
		{
			Missing.Emplace(Pair.Value.Distance, FQueuedChunk{ Pair.Key, Pair.Value.bVisible });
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
		if (Chunks.Contains(Queued.Key))
		{
			continue;
		}

		FChunk& Chunk = Chunks.Add(Queued.Key);
		Chunk.bVisible = Queued.bVisible;
		Chunk.bBuilding = true;
		++BuildingCount;

		Chunk.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION,
			[TerrainField = Field, Key = Queued.Key, ChunkWidth = ActiveChunkSize, Cell = ActiveCellSize]() -> TSharedPtr<FRafTerrainChunkMesh>
			{
				return RafTerrainMesher::BuildChunk(*TerrainField, Key, ChunkWidth, Cell);
			},
			UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}

void ARafWorldGenerator::AddFinishedChunks()
{
	TArray<FIntPoint> Finished;
	for (const TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		if (Pair.Value.bBuilding && Pair.Value.Task.IsCompleted())
		{
			Finished.Add(Pair.Key);
		}
	}
	if (Finished.IsEmpty())
	{
		return;
	}

	// nearest first, so the ground under the players appears before the far edge
	Finished.Sort([this](const FIntPoint& A, const FIntPoint& B) { return GetDistanceToNearestSource(A) < GetDistanceToNearestSource(B); });

	int32 AddedCount = 0;
	for (const FIntPoint& Key : Finished)
	{
		FChunk& Chunk = Chunks.FindChecked(Key);
		if (!Chunk.bDiscard && AddedCount >= MaxChunksAddedPerFrame)
		{
			// the rest wait for the next frame
			continue;
		}

		const TSharedPtr<FRafTerrainChunkMesh> ChunkMesh = Chunk.Task.GetResult();
		Chunk.Task = {};
		Chunk.bBuilding = false;
		--BuildingCount;

		if (Chunk.bDiscard || !ChunkMesh.IsValid())
		{
			Chunks.Remove(Key);
			continue;
		}

		++BuiltCount;
		TotalBuildSeconds += ChunkMesh->BuildSeconds;
		Chunk.Hash = ChunkMesh->Hash;
		Chunk.TriangleCount = ChunkMesh->Mesh.TriangleCount();

		if (ChunkMesh->RejectedTriangleCount > 0 && !bReportedRejectedTriangles)
		{
			bReportedRejectedTriangles = true;
			UE_LOG(LogRaf, Warning, TEXT("%s: chunk (%d, %d) dropped %d triangles that would have given an edge more than two faces, leaving small holes. Later chunks don't report this again."),
				*GetName(), Key.X, Key.Y, ChunkMesh->RejectedTriangleCount);
		}

		if (Chunk.TriangleCount > 0)
		{
			const UE::Geometry::FAxisAlignedBox3d MeshBounds = ChunkMesh->Mesh.GetBounds();
			Chunk.Bounds = FBox(ChunkMesh->Origin + MeshBounds.Min, ChunkMesh->Origin + MeshBounds.Max);
			Chunk.Component = CreateChunkComponent(*ChunkMesh, Chunk.bVisible);
			++AddedCount;
		}
	}

	if (!bReportedFirstArea && BuildingCount == 0 && QueueIndex >= Queue.Num() && BuiltCount > 0)
	{
		bReportedFirstArea = true;
		UE_LOG(LogRaf, Log, TEXT("%s %s: the terrain around the players is ready: %d chunks in %.1f s, %.1f ms per chunk on a worker thread."),
			RafWorld::MachineTag(GetWorld()), *GetName(), BuiltCount, FPlatformTime::Seconds() - GenerationStartTime, TotalBuildSeconds * 1000.0 / BuiltCount);
	}
}

FName ARafWorldGenerator::GetChunkComponentName(const FIntPoint& Chunk)
{
	return FName(*FString::Printf(TEXT("TerrainChunk_%d_%d"), Chunk.X, Chunk.Y));
}

UDynamicMeshComponent* ARafWorldGenerator::CreateChunkComponent(FRafTerrainChunkMesh& ChunkMesh, bool bVisible)
{
	// Every machine gives a chunk the same name and makes it addressable by that name, so a reference to it, such as a
	// character's ground in a movement correction, arrives as the receiving machine's own copy. A machine that hasn't
	// built that chunk yet leaves the reference empty until it has, as it does for level objects that aren't loaded.
	const FName ComponentName = GetChunkComponentName(ChunkMesh.Chunk);
	if (UObject* const Leftover = FindObjectFast<UObject>(this, ComponentName))
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: %s still existed when its chunk was added again, so it was renamed out of the way."), *GetName(), *ComponentName.ToString());
		Leftover->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
	}
	UDynamicMeshComponent* const Component = NewObject<UDynamicMeshComponent>(this, ComponentName, RF_Transient);
	Component->SetNetAddressable();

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
	if (TerrainMaterial)
	{
		Component->SetMaterial(0, TerrainMaterial);
	}

	Component->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Component->bUseAsyncCooking = true;
	Component->SetComplexAsSimpleCollisionEnabled(true, false);

	Component->SetMesh(MoveTemp(ChunkMesh.Mesh));
	Component->RegisterComponent();
	return Component;
}

void ARafWorldGenerator::RemoveChunk(const FIntPoint& Key)
{
	FChunk* const Chunk = Chunks.Find(Key);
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
	Chunks.Remove(Key);
}

void ARafWorldGenerator::DestroyChunkComponent(UDynamicMeshComponent* Component)
{
	Component->DestroyComponent();

	// garbage collection removes the component later, so free its name now in case the chunk comes back before then
	Component->Rename(nullptr, nullptr, REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
}

double ARafWorldGenerator::GetDistanceToChunk(const FVector& Location, const FIntPoint& Key) const
{
	const double Size = ActiveChunkSize;
	const double MinX = Key.X * Size;
	const double MinY = Key.Y * Size;
	const double DistanceX = FMath::Max3(MinX - Location.X, 0.0, Location.X - (MinX + Size));
	const double DistanceY = FMath::Max3(MinY - Location.Y, 0.0, Location.Y - (MinY + Size));
	return FMath::Sqrt(DistanceX * DistanceX + DistanceY * DistanceY);
}

double ARafWorldGenerator::GetDistanceToNearestSource(const FIntPoint& Key) const
{
	double Nearest = TNumericLimits<double>::Max();
	for (const FSource& Source : Sources)
	{
		Nearest = FMath::Min(Nearest, GetDistanceToChunk(Source.Location, Key));
	}
	return Nearest;
}

void ARafWorldGenerator::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = GetWorld();
	const double Size = ActiveChunkSize;
	int32 ShownCount = 0;
	int32 CollisionOnlyCount = 0;
	int32 EmptyCount = 0;
	int32 BuildingNow = 0;
	int64 TriangleTotal = 0;

	for (const TPair<FIntPoint, FChunk>& Pair : Chunks)
	{
		const FChunk& Chunk = Pair.Value;
		if (Chunk.bBuilding)
		{
			++BuildingNow;

			// a chunk being built has no bounds yet, so mark its footprint at the height of the nearest source
			double Height = GetActorLocation().Z;
			double Nearest = TNumericLimits<double>::Max();
			for (const FSource& Source : Sources)
			{
				const double Distance = GetDistanceToChunk(Source.Location, Pair.Key);
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Height = Source.Location.Z;
				}
			}
			const FVector Center((Pair.Key.X + 0.5) * Size, (Pair.Key.Y + 0.5) * Size, Height);
			DrawDebugBox(World, Center, FVector(Size * 0.5, Size * 0.5, 50.0), FColor::Yellow);
			continue;
		}

		if (!Chunk.Component.IsValid())
		{
			++EmptyCount;
			continue;
		}

		TriangleTotal += Chunk.TriangleCount;
		if (Chunk.bVisible)
		{
			++ShownCount;
		}
		else
		{
			++CollisionOnlyCount;
		}
		DrawDebugBox(World, Chunk.Bounds.GetCenter(), Chunk.Bounds.GetExtent(), Chunk.bVisible ? FColor::Green : FColor::Blue);
	}

	if (GEngine)
	{
		const FString Message = Field.IsValid()
			? FString::Printf(TEXT("%s world seed %d: %d chunks shown, %d collision only, %d empty, %d building, %d queued, %lld triangles, %.1f ms per chunk"),
				RafWorld::MachineTag(World), Seed, ShownCount, CollisionOnlyCount, EmptyCount, BuildingNow, Queue.Num() - QueueIndex, TriangleTotal,
				BuiltCount > 0 ? TotalBuildSeconds * 1000.0 / BuiltCount : 0.0)
			: FString::Printf(TEXT("%s world generator: waiting for the seed"), RafWorld::MachineTag(World));
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()), 0.0f, FColor::Green, Message);
	}
#endif
}
