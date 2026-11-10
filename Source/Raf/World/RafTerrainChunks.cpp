#include "RafTerrainChunks.h"
#include "RafTerrainChunkComponent.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "RafTerrainPainter.h"
#include "Raf.h"
#include "Async/ParallelFor.h"
#include "Components/DynamicMeshComponent.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"

void FRafTerrainChunks::Apply(const FRafTerrainWants& Wants, bool bUsesFarChunks)
{
	// blocks nobody sees any more show nothing; their chunks go below unless something else needs them
	TArray<FIntVector> GoneBlocks;
	for (const TPair<FIntVector, FBlock>& Pair : Blocks)
	{
		if (!Wants.Blocks.Contains(Pair.Key))
		{
			GoneBlocks.Add(Pair.Key);
		}
	}
	for (const FIntVector& Key : GoneBlocks)
	{
		ShowBlock(Key, EBlockShown::Nothing);
		Blocks.Remove(Key);
	}

	for (const TPair<FIntVector, FRafWantedBlock>& Pair : Wants.Blocks)
	{
		Blocks.FindOrAdd(Pair.Key).bNear = Pair.Value.bNear;
	}

	// remove the near chunks nobody needs any more, and without far chunks show or hide the rest
	TArray<FIntVector> Unwanted;
	for (TPair<FIntVector, FChunk>& Pair : NearChunks)
	{
		const FRafWantedChunk* const Entry = Wants.NearChunks.Find(Pair.Key);
		if (!Entry)
		{
			// a block that shows its near chunks keeps them until its far chunk is ready to take over
			const FBlock* const Block = Blocks.Find(FRafTerrainGrid::GetBlockOf(Pair.Key));
			if (!Block || Block->Shown != EBlockShown::Near)
			{
				Unwanted.Add(Pair.Key);
			}
			continue;
		}

		FChunk& Chunk = Pair.Value;
		Chunk.bDiscard = false;
		if (!bUsesFarChunks)
		{
			SetChunkVisible(Chunk, Entry->bVisible);
		}
	}
	for (const FIntVector& Key : Unwanted)
	{
		RemoveChunk(Key, ERafTerrainLod::Near);
	}

	// a far chunk is needed while its block is far, and kept while it shows until the block's near chunks are ready
	TArray<FIntVector> UnwantedFar;
	for (TPair<FIntVector, FChunk>& Pair : FarChunks)
	{
		const FRafWantedBlock* const Entry = Wants.Blocks.Find(Pair.Key);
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
		RemoveChunk(Key, ERafTerrainLod::Far);
	}

	for (TPair<FIntVector, FBlock>& Pair : Blocks)
	{
		ResolveBlock(Pair.Key, Pair.Value);
	}

	// queue the missing chunks, nearest first
	TArray<TPair<double, FQueuedChunk>> Missing;
	for (const TPair<FIntVector, FRafWantedChunk>& Pair : Wants.NearChunks)
	{
		if (Pair.Value.bLoad && !NearChunks.Contains(Pair.Key))
		{
			Missing.Emplace(Pair.Value.Distance, FQueuedChunk{ Pair.Key, Pair.Value.bVisible, ERafTerrainLod::Near });
		}
	}
	for (const TPair<FIntVector, FRafWantedBlock>& Pair : Wants.Blocks)
	{
		if (!Pair.Value.bNear && Pair.Value.bLoad && !FarChunks.Contains(Pair.Key))
		{
			Missing.Emplace(Pair.Value.Distance, FQueuedChunk{ Pair.Key, true, ERafTerrainLod::Far });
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

void FRafTerrainChunks::LaunchBuilds(const FRafTerrainChunkContext& Context, int32 MaxBuilding)
{
	while (BuildingCount < MaxBuilding && QueueIndex < Queue.Num())
	{
		const FQueuedChunk Queued = Queue[QueueIndex++];
		TMap<FIntVector, FChunk>& Map = GetMutableMap(Queued.Lod);
		if (Map.Contains(Queued.Key))
		{
			continue;
		}

		FChunk& Chunk = Map.Add(Queued.Key);
		Chunk.bVisible = Queued.bVisible;
		Chunk.bBuilding = true;
		++BuildingCount;

		Chunk.Task = UE::Tasks::Launch(UE_SOURCE_LOCATION,
			[TerrainField = Context.Field, Biomes = Context.Biomes, View = Context.View, Version = Context.PaintVersion, Key = Queued.Key, Layout = Context.Grid.GetLayout(Queued.Lod)]() -> TSharedPtr<FRafTerrainChunkMesh>
			{
				const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = BuildChunk(*TerrainField, Biomes.Get(), View, Key, Layout);
				ChunkMesh->PaintVersion = Version;
				return ChunkMesh;
			},
			UE::Tasks::ETaskPriority::BackgroundNormal);
	}
}

bool FRafTerrainChunks::AddFinished(const FRafTerrainChunkContext& Context, bool bUsesFarChunks, TConstArrayView<FRafTerrainSource> Sources, int32 MaxAdded)
{
	struct FFinished
	{
		FIntVector Key = FIntVector::ZeroValue;
		ERafTerrainLod Lod = ERafTerrainLod::Near;
		double Distance = 0.0;
	};
	TArray<FFinished> Finished;
	for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetMap(Lod))
		{
			if (Pair.Value.bBuilding && Pair.Value.Task.IsCompleted())
			{
				Finished.Add({ Pair.Key, Lod, RafTerrainStreaming::GetDistanceToNearest(Context.Grid, Sources, Pair.Key, Lod) });
			}
		}
	}
	if (Finished.IsEmpty())
	{
		return false;
	}

	// nearest first, so the ground under the players appears before the far edge
	Finished.Sort([](const FFinished& A, const FFinished& B) { return A.Distance < B.Distance; });

	int32 AddedCount = 0;
	for (const FFinished& Entry : Finished)
	{
		const FIntVector Key = Entry.Key;
		const bool bFar = Entry.Lod == ERafTerrainLod::Far;
		TMap<FIntVector, FChunk>& Map = GetMutableMap(Entry.Lod);
		FChunk* Chunk = &Map.FindChecked(Key);
		if (!Chunk->bDiscard && AddedCount >= MaxAdded)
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

		++Stats.BuiltCount;
		Stats.FarBuiltCount += bFar ? 1 : 0;
		Stats.TotalBuildSeconds += ChunkMesh->BuildSeconds;
		Chunk->Hash = ChunkMesh->Hash;
		Chunk->TriangleCount = ChunkMesh->Mesh.TriangleCount();
		if (Chunk->TriangleCount > 0)
		{
			++Stats.MeshedCount;
			Stats.MeshedBuildSeconds += ChunkMesh->BuildSeconds;
		}

		if (ChunkMesh->RejectedTriangleCount > 0 && !bReportedRejectedTriangles)
		{
			bReportedRejectedTriangles = true;
			UE_LOG(LogRaf, Warning, TEXT("%s: %schunk (%d, %d, %d) dropped %d triangles that would have given an edge more than two faces, leaving small holes. Later chunks don't report this again."),
				*Context.Owner->GetName(), bFar ? TEXT("far ") : TEXT(""), Key.X, Key.Y, Key.Z, ChunkMesh->RejectedTriangleCount);
		}

		if (Chunk->TriangleCount > 0 && Context.Biomes.IsValid() && ChunkMesh->PaintVersion != Context.PaintVersion)
		{
			// the biomes or the view changed while the chunk was building
			RafTerrainPainter::PaintChunk(*Context.Field, *Context.Biomes, Context.View, ChunkMesh->Origin, Context.Grid.GetLayout(Entry.Lod), ChunkMesh->Mesh);
			ChunkMesh->PaintVersion = Context.PaintVersion;
		}

		// With far chunks, the chunk's block decides whether it shows, now that the chunk is ready. A near chunk outside
		// every block is only there to collide with.
		if (bUsesFarChunks)
		{
			const FIntVector BlockKey = bFar ? Key : FRafTerrainGrid::GetBlockOf(Key);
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
			Chunk->Component = RafTerrainChunkComponent::Create(*Context.Owner, *Context.Root, *ChunkMesh, Entry.Lod, Chunk->bVisible, Context.Material);
			++AddedCount;
		}
	}
	return true;
}

int32 FRafTerrainChunks::Repaint(const FRafTerrainChunkContext& Context)
{
	if (!Context.Field.IsValid() || !Context.Biomes.IsValid())
	{
		return 0;
	}

	const FRafTerrainChunkLayout Layouts[2] = { Context.Grid.GetLayout(ERafTerrainLod::Near), Context.Grid.GetLayout(ERafTerrainLod::Far) };
	TArray<UDynamicMeshComponent*> Components;
	TArray<UE::Geometry::FDynamicMesh3*> Meshes;
	TArray<FVector> Origins;
	TArray<const FRafTerrainChunkLayout*> MeshLayouts;
	for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetMap(Lod))
		{
			UDynamicMeshComponent* const Component = Pair.Value.Component.Get();
			UE::Geometry::FDynamicMesh3* const Mesh = Component ? Component->GetMesh() : nullptr;
			if (Mesh)
			{
				Components.Add(Component);
				Meshes.Add(Mesh);
				Origins.Add(Context.Grid.GetChunkOrigin(Pair.Key, Lod));
				MeshLayouts.Add(&Layouts[Lod == ERafTerrainLod::Far ? 1 : 0]);
			}
		}
	}

	// Each chunk's paint depends only on its own mesh and the fields, so they're painted in parallel. Only the paint
	// overlays change, so the render proxy is rebuilt but the collision isn't.
	const TSharedRef<const FRafTerrainField> TerrainField = Context.Field.ToSharedRef();
	const TSharedRef<const FRafBiomeField> Biomes = Context.Biomes.ToSharedRef();
	const ERafBiomeView View = Context.View;
	ParallelFor(Meshes.Num(), [&Meshes, &Origins, &MeshLayouts, &TerrainField, &Biomes, View](int32 Index)
	{
		RafTerrainPainter::PaintChunk(*TerrainField, *Biomes, View, Origins[Index], *MeshLayouts[Index], *Meshes[Index]);
	});

	UMaterialInterface* const Material = Context.Material;
	for (UDynamicMeshComponent* const Component : Components)
	{
		if (Material && Component->GetMaterial(0) != Material)
		{
			Component->SetMaterial(0, Material);
		}
		Component->NotifyMeshUpdated();
	}
	return Components.Num();
}

void FRafTerrainChunks::Clear()
{
	for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
	{
		for (const TPair<FIntVector, FChunk>& Pair : GetMap(Lod))
		{
			if (UDynamicMeshComponent* const Component = Pair.Value.Component.Get())
			{
				RafTerrainChunkComponent::Destroy(*Component);
			}
		}
	}

	// running builds hold their own reference to the field, so they finish safely and their results are dropped
	NearChunks.Empty();
	FarChunks.Empty();
	Blocks.Empty();
	Queue.Reset();
	QueueIndex = 0;
	BuildingCount = 0;
}

TSharedRef<FRafTerrainChunkMesh> FRafTerrainChunks::BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, const FIntVector& Key, const FRafTerrainChunkLayout& Layout)
{
	const double StartTime = FPlatformTime::Seconds();
	const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = RafTerrainMesher::BuildChunk(Field, Key, Layout);
	if (Biomes)
	{
		ChunkMesh->PaintHash = RafTerrainPainter::PaintChunk(Field, *Biomes, View, ChunkMesh->Origin, Layout, ChunkMesh->Mesh);
	}
	ChunkMesh->BuildSeconds = FPlatformTime::Seconds() - StartTime;
	return ChunkMesh;
}

bool FRafTerrainChunks::IsBlockNear(const FIntVector& Block) const
{
	const FBlock* const Existing = Blocks.Find(Block);
	return Existing && Existing->bNear;
}

void FRafTerrainChunks::RemoveChunk(const FIntVector& Key, ERafTerrainLod Lod)
{
	TMap<FIntVector, FChunk>& Map = GetMutableMap(Lod);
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
		RafTerrainChunkComponent::Destroy(*Component);
	}
	Map.Remove(Key);
}

void FRafTerrainChunks::ResolveBlock(const FIntVector& Key, FBlock& Block)
{
	const FChunk* const Far = FarChunks.Find(Key);
	const bool bFarReady = Far && !Far->bBuilding;
	bool bNearReady = true;
	for (const FIntVector& NearKey : FRafTerrainGrid::GetNearChunksOf(Key))
	{
		const FChunk* const Near = NearChunks.Find(NearKey);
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
		RemoveChunk(Key, ERafTerrainLod::Far);
	}
}

void FRafTerrainChunks::ShowBlock(const FIntVector& Key, EBlockShown Shown)
{
	if (FChunk* const Far = FarChunks.Find(Key))
	{
		SetChunkVisible(*Far, Shown == EBlockShown::Far);
	}
	for (const FIntVector& NearKey : FRafTerrainGrid::GetNearChunksOf(Key))
	{
		if (FChunk* const Near = NearChunks.Find(NearKey))
		{
			SetChunkVisible(*Near, Shown == EBlockShown::Near);
		}
	}
}

void FRafTerrainChunks::SetChunkVisible(FChunk& Chunk, bool bVisible)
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
