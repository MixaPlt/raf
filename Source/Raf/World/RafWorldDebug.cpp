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
	 *  the same terrain. Without a position it uses the local player's pawn.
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
		}
		else
		{
			const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
			const APawn* const Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (!Pawn)
			{
				Ar.Logf(TEXT("%s raf.World.ChunkHash: no local pawn, so give a position: raf.World.ChunkHash <X> <Y>"), MachineTag(World));
				return;
			}
			Location = Pawn->GetActorLocation();
		}

		const FIntPoint Chunk = Generator->GetChunkAt(Location);
		const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = RafTerrainMesher::BuildChunk(*Field, Chunk, Generator->GetActiveChunkSize(), Generator->GetActiveCellSize());

		const FString Message = FString::Printf(TEXT("%s raf.World.ChunkHash: seed %d, chunk (%d, %d) at X %.0f Y %.0f: %d vertices, %d triangles, hash %08X, built in %.1f ms"),
			MachineTag(World), Field->GetSeed(), Chunk.X, Chunk.Y, Location.X, Location.Y,
			ChunkMesh->Mesh.VertexCount(), ChunkMesh->Mesh.TriangleCount(), ChunkMesh->Hash, ChunkMesh->BuildSeconds * 1000.0);
		Ar.Log(Message);
		UE_LOG(LogRaf, Log, TEXT("%s"), *Message);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ChunkHashCommand(
		TEXT("raf.World.ChunkHash"),
		TEXT("raf.World.ChunkHash [X Y]: builds the terrain chunk at a world position (default: under your pawn) and logs its hash. Run it on the host and a client with the same X Y, for example through raf.Debug.ExecOn; equal hashes mean both machines build the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ChunkHash));
}

#endif // !UE_BUILD_SHIPPING
