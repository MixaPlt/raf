// The world generator's debug views, and its development console commands, which don't exist in shipping builds.

#include "RafWorldDebug.h"
#include "RafTerrainChunks.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "RafWorldGenerator.h"
#include "Raf.h"
#include "Components/DynamicMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

namespace RafWorldDebug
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

	/** Returns "[host]" or "[client]", so the screen and log show which machine reported */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}
}

void FRafWorldDebugViews::Draw(const ARafWorldGenerator& Generator)
{
	if (RafWorldDebug::CVarDebugWorld.GetValueOnGameThread())
	{
		DrawChunks(Generator);
	}
	if (RafWorldDebug::CVarDebugCaves.GetValueOnGameThread())
	{
		DrawCaves(Generator);
	}
}

void FRafWorldDebugViews::DrawChunks(const ARafWorldGenerator& Generator) const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = Generator.GetWorld();
	const FRafTerrainChunks& Chunks = Generator.GetChunks();
	const FRafTerrainGrid& Grid = Generator.GetGrid();
	int32 ShownCount = 0;
	int32 FarCount = 0;
	int32 CollisionOnlyCount = 0;
	int32 EmptyCount = 0;
	int32 BuildingNow = 0;
	int64 TriangleTotal = 0;

	for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
	{
		const bool bFar = Lod == ERafTerrainLod::Far;
		const FVector HalfSize(Grid.GetChunkWidth(Lod) * 0.5);
		for (const TPair<FIntVector, FRafTerrainChunks::FChunk>& Pair : Chunks.GetMap(Lod))
		{
			const FRafTerrainChunks::FChunk& Chunk = Pair.Value;
			if (Chunk.bBuilding)
			{
				++BuildingNow;

				// a chunk being built has no mesh yet, so draw its whole cube
				DrawDebugBox(World, Grid.GetChunkOrigin(Pair.Key, Lod) + HalfSize, HalfSize, FColor::Yellow);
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
		const FRafTerrainBuildStats& Stats = Chunks.GetStats();
		const FString Message = Generator.GetTerrainField().IsValid()
			? FString::Printf(TEXT("%s world seed %d: %d chunks shown, %d far, %d collision only, %d empty, %d building, %d queued, %lld triangles, %.1f ms per chunk with terrain, %.2f ms per empty one"),
				RafWorldDebug::MachineTag(World), Generator.GetSeed(), ShownCount, FarCount, CollisionOnlyCount, EmptyCount, BuildingNow, Chunks.GetQueuedCount(), TriangleTotal,
				Stats.MeshedCount > 0 ? Stats.MeshedBuildSeconds * 1000.0 / Stats.MeshedCount : 0.0,
				Stats.BuiltCount > Stats.MeshedCount ? (Stats.TotalBuildSeconds - Stats.MeshedBuildSeconds) * 1000.0 / (Stats.BuiltCount - Stats.MeshedCount) : 0.0)
			: FString::Printf(TEXT("%s world generator: waiting for the seed"), RafWorldDebug::MachineTag(World));
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Generator.GetUniqueID()), 0.0f, FColor::Green, Message);
	}
#endif
}

void FRafWorldDebugViews::DrawCaves(const ARafWorldGenerator& Generator)
{
#if ENABLE_DRAW_DEBUG
	const UWorld* const World = Generator.GetWorld();
	const TSharedPtr<const FRafTerrainField> Field = Generator.GetTerrainField();
	const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	if (!Field.IsValid() || !Field->GetSettings().bCaves || !PlayerController)
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// Sampling the caves is slow, so the points are found again only for a new field or once the view has moved on
	if (CaveField.Pin() != Field || FVector::Dist(ViewLocation, CaveCenter) > RafWorldDebug::CaveDebugRefresh)
	{
		CaveField = Field;
		CaveCenter = ViewLocation;
		CavePoints.Reset();

		const FRafTerrainSettings& Settings = Field->GetSettings();
		const double Step = RafWorldDebug::CaveDebugStep;
		const double Radius = RafWorldDebug::CaveDebugRadius;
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
						CavePoints.Add(Point);
					}
				}
			}
		}
	}

	for (const FVector& Point : CavePoints)
	{
		DrawDebugPoint(World, Point, 6.0f, FColor::Orange);
	}
#endif
}

#if !UE_BUILD_SHIPPING

namespace RafWorldDebug
{
	/**
	 *  Builds the chunk at a world position from scratch and logs its hash, so two machines can check that they build
	 *  the same terrain. Without a position it uses the local player's pawn, and without a height the ground's. With
	 *  "far" after the position, it builds the far chunk there instead.
	 */
	void ChunkHash(const TArray<FString>& InArgs, UWorld* World, FOutputDevice& Ar)
	{
		TArray<FString> Args = InArgs;
		const bool bFar = !Args.IsEmpty() && Args.Last().Equals(TEXT("far"), ESearchCase::IgnoreCase);
		if (bFar)
		{
			Args.Pop();
		}

		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		if (!Field.IsValid())
		{
			Ar.Logf(TEXT("%s raf.World.ChunkHash: this world has no world generator with a seed yet."), MachineTag(World));
			return;
		}

		FVector Location = FVector::ZeroVector;
		if (Args.Num() >= 2)
		{
			Location.X = FCString::Atod(*Args[0]);
			Location.Y = FCString::Atod(*Args[1]);
			// without a height, the chunk the ground passes through, since most chunks are empty water or rock
			Location.Z = Args.Num() >= 3 ? FCString::Atod(*Args[2]) : Field->GetGroundHeight(Location.X, Location.Y);
		}
		else
		{
			const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
			const APawn* const Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (!Pawn)
			{
				Ar.Logf(TEXT("%s raf.World.ChunkHash: no local pawn, so give a position: raf.World.ChunkHash <X> <Y> [<Z>] [far]"), MachineTag(World));
				return;
			}
			Location = Pawn->GetActorLocation();
		}

		// painted with the surfaces whatever raf.Biomes.View shows, so the paint hash compares the same thing on every machine
		const ERafTerrainLod Lod = bFar ? ERafTerrainLod::Far : ERafTerrainLod::Near;
		const FRafTerrainGrid& Grid = Generator->GetGrid();
		const FIntVector Chunk = Grid.GetChunkAt(Location, Lod);
		const TSharedPtr<const FRafBiomeField> Biomes = Generator->GetBiomeField();
		// the hash covers positions and triangles, not normals, so the shading doesn't change it
		const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = FRafTerrainChunks::BuildChunk(*Field, Biomes.Get(), ERafBiomeView::Surfaces, Chunk, Grid.GetLayout(Lod));

		const FString PaintText = Biomes.IsValid() ? FString::Printf(TEXT(", paint hash %08X"), ChunkMesh->PaintHash) : FString();
		const FString Message = FString::Printf(TEXT("%s raf.World.ChunkHash: seed %d, %schunk (%d, %d, %d) at X %.0f Y %.0f Z %.0f: %d vertices, %d triangles, hash %08X%s, built in %.1f ms"),
			MachineTag(World), Field->GetSeed(), bFar ? TEXT("far ") : TEXT(""), Chunk.X, Chunk.Y, Chunk.Z, Location.X, Location.Y, Location.Z,
			ChunkMesh->Mesh.VertexCount(), ChunkMesh->Mesh.TriangleCount(), ChunkMesh->Hash, *PaintText, ChunkMesh->BuildSeconds * 1000.0);
		Ar.Log(Message);
		UE_LOG(LogRaf, Log, TEXT("%s"), *Message);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ChunkHashCommand(
		TEXT("raf.World.ChunkHash"),
		TEXT("raf.World.ChunkHash [X Y [Z]] [far]: builds the terrain chunk at a world position (default: where your pawn is; without Z, where the ground is at X Y), or with far the far chunk there, and logs its hash, and with biomes its paint hash. Run it on the host and a client with the same position, for example through raf.Debug.ExecOn; equal hashes mean both machines build and paint the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ChunkHash));
}

#endif // !UE_BUILD_SHIPPING
