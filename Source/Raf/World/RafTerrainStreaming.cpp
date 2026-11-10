#include "RafTerrainStreaming.h"
#include "RafVehicle.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace RafTerrainStreaming
{
	void GatherSources(const UWorld& World, bool bServer, const FRafTerrainRadii& Radii, TArray<FRafTerrainSource>& OutSources)
	{
		for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It; ++It)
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

			OutSources.Add({ Location, bLocal ? Radii.Generation : Radii.Collision, bLocal });
		}

		// every machine simulates vehicle physics, so each keeps ground under every vehicle it has
		for (TActorIterator<ARafVehicle> It(&World); It; ++It)
		{
			OutSources.Add({ It->GetActorLocation(), Radii.Collision, false });
		}
	}

	void FindWanted(const FRafTerrainGrid& Grid, const FRafTerrainRadii& Radii, TConstArrayView<FRafTerrainSource> Sources,
		TFunctionRef<bool(const FIntVector& Block)> WasBlockNear, FRafTerrainWants& OutWants)
	{
		OutWants.NearChunks.Reset();
		OutWants.Blocks.Reset();

		const bool bFarChunks = Radii.UsesFarChunks();
		for (const FRafTerrainSource& Source : Sources)
		{
			if (bFarChunks && Source.bVisible)
			{
				// what a local player sees: blocks out to Generation Radius, and the near ones within Detail Radius
				const double KeepRadius = Radii.Generation + Radii.UnloadMargin;
				const FIntVector Center = Grid.GetChunkAt(Source.Location, ERafTerrainLod::Far);
				const int32 Reach = FMath::CeilToInt32(KeepRadius / Grid.GetChunkWidth(ERafTerrainLod::Far));
				for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
				{
					for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
					{
						for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
						{
							const FIntVector Key = Center + FIntVector(OffsetX, OffsetY, OffsetZ);
							const double Distance = Grid.GetDistanceToChunk(Source.Location, Key, ERafTerrainLod::Far);
							if (Distance > KeepRadius)
							{
								continue;
							}

							FRafWantedBlock& Entry = OutWants.Blocks.FindOrAdd(Key);
							Entry.Distance = FMath::Min(Entry.Distance, Distance);
							Entry.bLoad |= Distance <= Radii.Generation;
							// a near block turns back to far only past the margin, so moving back and forth doesn't swap it
							Entry.bNear |= Distance <= Radii.Detail || (WasBlockNear(Key) && Distance <= Radii.Detail + Radii.UnloadMargin);
						}
					}
				}
				continue;
			}

			// a sphere: the world has no top or bottom, so what's above and below counts as much as what's around
			const double KeepRadius = Source.Radius + Radii.UnloadMargin;
			const FIntVector Center = Grid.GetChunkAt(Source.Location);
			const int32 Reach = FMath::CeilToInt32(KeepRadius / Grid.ChunkSize);
			for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
			{
				for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
				{
					for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
					{
						const FIntVector Key = Center + FIntVector(OffsetX, OffsetY, OffsetZ);
						const double Distance = Grid.GetDistanceToChunk(Source.Location, Key);
						if (Distance > KeepRadius)
						{
							continue;
						}

						FRafWantedChunk& Entry = OutWants.NearChunks.FindOrAdd(Key);
						Entry.Distance = FMath::Min(Entry.Distance, Distance);
						// new chunks load within the radius, and existing ones stay until they're past the margin
						Entry.bLoad |= Distance <= Source.Radius;
						Entry.bVisible |= Source.bVisible;
					}
				}
			}
		}

		// a near block needs all its near chunks
		for (const TPair<FIntVector, FRafWantedBlock>& Pair : OutWants.Blocks)
		{
			if (!Pair.Value.bNear)
			{
				continue;
			}
			for (const FIntVector& Key : FRafTerrainGrid::GetNearChunksOf(Pair.Key))
			{
				FRafWantedChunk& Entry = OutWants.NearChunks.FindOrAdd(Key);
				Entry.Distance = FMath::Min(Entry.Distance, GetDistanceToNearest(Grid, Sources, Key, ERafTerrainLod::Near));
				Entry.bLoad = true;
				Entry.bVisible = true;
			}
		}
	}

	double GetDistanceToNearest(const FRafTerrainGrid& Grid, TConstArrayView<FRafTerrainSource> Sources, const FIntVector& Key, ERafTerrainLod Lod)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FRafTerrainSource& Source : Sources)
		{
			Nearest = FMath::Min(Nearest, Grid.GetDistanceToChunk(Source.Location, Key, Lod));
		}
		return Nearest;
	}
}
