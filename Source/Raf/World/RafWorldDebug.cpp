// Development console commands for the world generator. None of this exists in shipping builds.

#include "RafWorldGenerator.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "Raf.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"

#if !UE_BUILD_SHIPPING

namespace RafWorldDebug
{
	/** Returns "[host]" or "[client]", so the log shows which PIE window ran a command */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}

	/**
	 *  Builds the chunk at a world position from scratch and logs its hash, so two machines can check that they build
	 *  the same terrain. Without a position it uses the local player's pawn, and without a height the ground's.
	 */
	void ChunkHash(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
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
				Ar.Logf(TEXT("%s raf.World.ChunkHash: no local pawn, so give a position: raf.World.ChunkHash <X> <Y> [<Z>]"), MachineTag(World));
				return;
			}
			Location = Pawn->GetActorLocation();
		}

		// painted with the surfaces whatever raf.Biomes.View shows, so the paint hash compares the same thing on every machine
		const FIntVector Chunk = Generator->GetChunkAt(Location);
		const TSharedPtr<const FRafBiomeField> Biomes = Generator->GetBiomeField();
		// the hash covers positions and triangles, not normals, so the shading doesn't change it
		const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = RafTerrainMesher::BuildChunk(*Field, Biomes.Get(), ERafBiomeView::Surfaces, Chunk, Generator->GetActiveChunkSize(), Generator->GetActiveCellSize(), Generator->bFlatShading);

		const FString PaintText = Biomes.IsValid() ? FString::Printf(TEXT(", paint hash %08X"), ChunkMesh->PaintHash) : FString();
		const FString Message = FString::Printf(TEXT("%s raf.World.ChunkHash: seed %d, chunk (%d, %d, %d) at X %.0f Y %.0f Z %.0f: %d vertices, %d triangles, hash %08X%s, built in %.1f ms"),
			MachineTag(World), Field->GetSeed(), Chunk.X, Chunk.Y, Chunk.Z, Location.X, Location.Y, Location.Z,
			ChunkMesh->Mesh.VertexCount(), ChunkMesh->Mesh.TriangleCount(), ChunkMesh->Hash, *PaintText, ChunkMesh->BuildSeconds * 1000.0);
		Ar.Log(Message);
		UE_LOG(LogRaf, Log, TEXT("%s"), *Message);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ChunkHashCommand(
		TEXT("raf.World.ChunkHash"),
		TEXT("raf.World.ChunkHash [X Y [Z]]: builds the terrain chunk at a world position (default: where your pawn is; without Z, where the ground is at X Y) and logs its hash, and with biomes its paint hash. Run it on the host and a client with the same position, for example through raf.Debug.ExecOn; equal hashes mean both machines build and paint the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ChunkHash));
}

#endif // !UE_BUILD_SHIPPING
