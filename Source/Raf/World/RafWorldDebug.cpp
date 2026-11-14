// The world generator's debug views, and its development console commands, which don't exist in shipping builds.

#include "RafWorldDebug.h"
#include "RafBiomeField.h"
#include "RafBiomeLibrary.h"
#include "RafTerrainChunks.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "RafWorldGenerator.h"
#include "Raf.h"
#include "Async/ParallelFor.h"
#include "Components/DynamicMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/Crc.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"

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
	/** Folds a normal into Hash, rounded to a ten-thousandth, as the mesh hash rounds positions to a tenth of a millimeter */
	uint32 HashRounded(const FVector3f& Normal, uint32 Hash)
	{
		const int32 Rounded[3] = {
			FMath::RoundToInt32(static_cast<double>(Normal.X) * 10000.0),
			FMath::RoundToInt32(static_cast<double>(Normal.Y) * 10000.0),
			FMath::RoundToInt32(static_cast<double>(Normal.Z) * 10000.0)
		};
		return FCrc::MemCrc32(Rounded, sizeof(Rounded), Hash);
	}

	/** Folds a UV in meters into Hash, rounded to a tenth of a millimeter, as the mesh hash rounds positions */
	uint32 HashRounded(const FVector2f& UV, uint32 Hash)
	{
		const int32 Rounded[2] = {
			FMath::RoundToInt32(static_cast<double>(UV.X) * 10000.0),
			FMath::RoundToInt32(static_cast<double>(UV.Y) * 10000.0)
		};
		return FCrc::MemCrc32(Rounded, sizeof(Rounded), Hash);
	}

	/**
	 *  Returns a hash of how Mesh is shaded, which the mesh hash leaves out: the vertex normals, which steer the paint, the
	 *  normals the triangles are lit with (one per face with flat shading), and UV0.
	 */
	uint32 HashShading(const UE::Geometry::FDynamicMesh3& Mesh)
	{
		uint32 Hash = 0;
		if (Mesh.HasVertexNormals())
		{
			for (const int32 VertexID : Mesh.VertexIndicesItr())
			{
				Hash = HashRounded(Mesh.GetVertexNormal(VertexID), Hash);
			}
		}

		const UE::Geometry::FDynamicMeshAttributeSet* const Attributes = Mesh.HasAttributes() ? Mesh.Attributes() : nullptr;
		const UE::Geometry::FDynamicMeshNormalOverlay* const Normals = Attributes ? Attributes->PrimaryNormals() : nullptr;
		const UE::Geometry::FDynamicMeshUVOverlay* const UVs = Attributes ? Attributes->PrimaryUV() : nullptr;
		constexpr int32 Unset = INDEX_NONE;
		for (const int32 TriangleID : Mesh.TriangleIndicesItr())
		{
			// corner by corner, since flat shading gives each corner an element of its own
			const UE::Geometry::FIndex3i NormalElements = Normals ? Normals->GetTriangle(TriangleID) : UE::Geometry::FIndex3i::Invalid();
			const UE::Geometry::FIndex3i UVElements = UVs ? UVs->GetTriangle(TriangleID) : UE::Geometry::FIndex3i::Invalid();
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Hash = NormalElements[Corner] >= 0 ? HashRounded(Normals->GetElement(NormalElements[Corner]), Hash) : FCrc::MemCrc32(&Unset, sizeof(Unset), Hash);
				Hash = UVElements[Corner] >= 0 ? HashRounded(UVs->GetElement(UVElements[Corner]), Hash) : FCrc::MemCrc32(&Unset, sizeof(Unset), Hash);
			}
		}
		return Hash;
	}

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
		const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = FRafTerrainChunks::BuildChunk(*Field, Biomes.Get(), ERafBiomeView::Surfaces, Chunk, Grid.GetLayout(Lod));

		const FString PaintText = Biomes.IsValid() ? FString::Printf(TEXT(", paint hash %08X"), ChunkMesh->PaintHash) : FString();
		// Into LogRaf through the output device alone: a console's device passes what it gets on to the log, and under
		// -ExecCmds the device is the log itself, so logging it separately as well would log it twice
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log,
			TEXT("%s raf.World.ChunkHash: seed %d, %schunk (%d, %d, %d) at X %.0f Y %.0f Z %.0f: %d vertices, %d triangles, hash %08X, shading hash %08X%s, built in %.1f ms"),
			MachineTag(World), Field->GetSeed(), bFar ? TEXT("far ") : TEXT(""), Chunk.X, Chunk.Y, Chunk.Z, Location.X, Location.Y, Location.Z,
			ChunkMesh->Mesh.VertexCount(), ChunkMesh->Mesh.TriangleCount(), ChunkMesh->Hash, HashShading(ChunkMesh->Mesh), *PaintText, ChunkMesh->BuildSeconds * 1000.0);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ChunkHashCommand(
		TEXT("raf.World.ChunkHash"),
		TEXT("raf.World.ChunkHash [X Y [Z]] [far]: builds the terrain chunk at a world position (default: where your pawn is; without Z, where the ground is at X Y), or with far the far chunk there, and logs the hash of its mesh (positions and triangles), the hash of its shading (normals and UV0), and with biomes its paint hash. Run it on the host and a client with the same position, for example through raf.Debug.ExecOn; equal hashes mean both machines build, shade and paint the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ChunkHash));

	/** Radius raf.World.HashArea builds within when none is given */
	constexpr double DefaultHashAreaRadius = 20000.0;

	/** Most chunks raf.World.HashArea builds at once, so a mistyped radius doesn't freeze the game for minutes */
	constexpr int32 MaxHashAreaChunks = 4096;

	/** Largest radius or coordinate raf.World.HashArea takes, in cm, well within what chunk coordinates can count to */
	constexpr double MaxHashAreaNumber = 1.0e12;

	/** A chunk raf.World.HashArea builds, and what came out */
	struct FAreaChunk
	{
		ERafTerrainLod Lod = ERafTerrainLod::Near;
		FIntVector Key = FIntVector::ZeroValue;
		int32 VertexCount = 0;
		int32 TriangleCount = 0;
		int32 RejectedTriangleCount = 0;
		uint32 Hash = 0;
		/** Hash of the normals and UV0 (HashShading), which the mesh hash leaves out */
		uint32 ShadingHash = 0;
		uint32 PaintHash = 0;
		double BuildSeconds = 0.0;
		/** Whether this machine already had the chunk, built by streaming, and the mesh hash of its copy */
		bool bHadCopy = false;
		uint32 CopyHash = 0;
	};

	/** Returns whether Text is a number, with an optional sign and decimal point */
	bool IsNumber(const FString& Text)
	{
		bool bHasDigit = false;
		for (const TCHAR Char : Text)
		{
			bHasDigit |= FChar::IsDigit(Char);
		}
		return bHasDigit && Text.IsNumeric();
	}

	/** Returns whether Text is a whole number with an optional sign, short enough that FCString::Atoi64 can't overflow */
	bool IsWholeNumber(const FString& Text)
	{
		const int32 Start = (Text.StartsWith(TEXT("-")) || Text.StartsWith(TEXT("+"))) ? 1 : 0;
		if (Text.Len() <= Start || Text.Len() - Start > 18)
		{
			return false;
		}
		for (int32 Index = Start; Index < Text.Len(); ++Index)
		{
			if (!FChar::IsDigit(Text[Index]))
			{
				return false;
			}
		}
		return true;
	}

	/**
	 *  Builds every piece each layer of Field keeps again from scratch and compares it with the kept one. Returns a
	 *  sentence per layer for the log, and sets bOutAllMatch to whether every piece matched.
	 */
	FString VerifyLayers(const FRafTerrainField& Field, bool& bOutAllMatch)
	{
		FString Text;
		bOutAllMatch = true;
		for (const IRafWorldLayer* const Layer : Field.GetLayers())
		{
			TArray<FString> Mismatches;
			const int32 Compared = Layer->Verify(Mismatches);
			Text += Compared == 0 ? FString::Printf(TEXT(" %s: nothing kept yet."), Layer->GetName())
				: Mismatches.IsEmpty() ? FString::Printf(TEXT(" %s: the %d pieces kept match fresh builds."), Layer->GetName(), Compared)
				: FString::Printf(TEXT(" %s: %d of the %d pieces kept differ from fresh builds: %s."), Layer->GetName(), Mismatches.Num(), Compared,
					*FString::Join(TArrayView<const FString>(Mismatches.GetData(), FMath::Min(Mismatches.Num(), 8)), TEXT(", ")));
			bOutAllMatch = bOutAllMatch && Mismatches.IsEmpty();

			// pieces dropped when the cache was emptied can't be checked, so say when that happened
			const int64 EmptiedCount = Layer->GetStats().EmptiedCount;
			if (EmptiedCount > 0)
			{
				Text += FString::Printf(TEXT(" Its cache was emptied %lld times, so only the pieces kept since were checked."), EmptiedCount);
			}
		}
		return Text;
	}

	/**
	 *  Builds every near and every far chunk within a radius of a point from scratch, on worker threads, and logs one
	 *  hash of all their meshes, one of their shading and one of their paint, so a code change can be shown to leave the
	 *  terrain as it was, and two machines or two builds can be compared. Writes every chunk's hashes to a file under
	 *  Saved/WorldHashes, to find the chunks that differ. It builds on a terrain field of its own, so it shares no layer
	 *  caches with streaming, and then checks that every piece that field's layers kept matches a fresh build. Without
	 *  seed=, it uses the world's seed.
	 */
	void HashArea(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		// Refusals and results go to LogRaf, since runs through raf.Debug.ExecOn or a command line are read in the log.
		// The output device takes them there alone: a console's device passes what it gets on to the log, and under
		// -ExecCmds the device is the log itself, so logging them separately as well would log every line twice.
		const auto Refuse = [World, &Ar](const FString& Reason)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.HashArea: %s"), MachineTag(World), *Reason);
		};

		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		if (!Generator)
		{
			Refuse(TEXT("this world has no world generator."));
			return;
		}

		int32 Seed = 0;
		TArray<double> Numbers;
		for (const FString& Arg : Args)
		{
			if (Arg.StartsWith(TEXT("seed="), ESearchCase::IgnoreCase))
			{
				const FString Value = Arg.Mid(5);
				const int64 Parsed = IsWholeNumber(Value) ? FCString::Atoi64(*Value) : 0;
				if (Parsed == 0 || Parsed < MIN_int32 || Parsed > MAX_int32)
				{
					Refuse(FString::Printf(TEXT("didn't understand the seed '%s'. Give a whole number other than 0."), *Value));
					return;
				}
				Seed = static_cast<int32>(Parsed);
			}
			else if (IsNumber(Arg) && Numbers.Num() < 4)
			{
				const double Number = FCString::Atod(*Arg);
				if (!FMath::IsFinite(Number) || FMath::Abs(Number) > MaxHashAreaNumber)
				{
					Refuse(FString::Printf(TEXT("%s is too big. Keep the radius and the position within %.0f cm."), *Arg, MaxHashAreaNumber));
					return;
				}
				Numbers.Add(Number);
			}
			else
			{
				Refuse(FString::Printf(TEXT("didn't understand '%s'. Use raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>]"), *Arg));
				return;
			}
		}
		if (Seed == 0)
		{
			Seed = Generator->GetSeed();
			if (Seed == 0)
			{
				Refuse(TEXT("the world has no seed yet, so give one: seed=<Seed>"));
				return;
			}
		}
		if (!Numbers.IsEmpty() && Numbers[0] < 0.0)
		{
			Refuse(TEXT("the radius can't be negative."));
			return;
		}

		// the grid play uses; before the generator plays it has none yet, so it's made from the same properties
		const FRafTerrainGrid Grid = Generator->GetGrid().ChunkSize > 0 ? Generator->GetGrid() : FRafTerrainGrid(Generator->ChunkSize, Generator->CellSize, Generator->bFlatShading);

		// Always a field of its own, even for the world's seed, so these builds share no layer caches with streaming, and
		// comparing them with the chunks this machine already has compares two separate builds
		const FRafWorldRecipe Recipe(Seed, Generator->Terrain, Grid);
		const TSharedRef<const FRafTerrainField> Field = MakeShared<const FRafTerrainField>(Recipe);
		const TSharedPtr<const FRafTerrainField> WorldField = Generator->GetTerrainField();
		const bool bWorldSeed = WorldField.IsValid() && WorldField->GetSeed() == Seed;
		// the world's chunks were built from the recipe at play start, so they compare only while the settings are the same
		const bool bWorldTerrain = bWorldSeed && Generator->GetRecipe().GetHash() == Recipe.GetHash();

		// the world's biomes when the seed is the world's; they keep nothing between reads, so sharing them changes nothing
		TSharedPtr<const FRafBiomeField> Biomes;
		if (bWorldSeed)
		{
			Biomes = Generator->GetBiomeField();
		}
		else if (Generator->BiomeLibrary)
		{
			FRafBiomeAssets Assets;
			Biomes = MakeShared<const FRafBiomeField>(*Generator->BiomeLibrary, Seed, Assets);
		}
		const double Radius = Numbers.IsEmpty() ? DefaultHashAreaRadius : Numbers[0];
		FVector Center;
		if (Numbers.Num() >= 3)
		{
			Center.X = Numbers[1];
			Center.Y = Numbers[2];
			// without a height, around where the ground is, where the surface is
			Center.Z = Numbers.Num() >= 4 ? Numbers[3] : Field->GetGroundHeight(Center.X, Center.Y);
		}
		else if (Numbers.Num() == 2)
		{
			Refuse(TEXT("give both X and Y, or neither."));
			return;
		}
		else
		{
			const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
			const APawn* const Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
			if (Pawn)
			{
				Center = Pawn->GetActorLocation();
			}
			else if (PlayerController)
			{
				FRotator ViewRotation;
				PlayerController->GetPlayerViewPoint(Center, ViewRotation);
			}
			else
			{
				Refuse(TEXT("no local player, so give a position: raf.World.HashArea <Radius> <X> <Y> [<Z>]"));
				return;
			}
		}

		// chunks to look at on each side of the point's chunk: one more than the radius needs, so a chunk exactly at the
		// radius counts below the point as it does above, even when the point lies on a chunk's face
		const auto GetReach = [&Grid, Radius](ERafTerrainLod Lod) { return FMath::CeilToDouble(Radius / Grid.GetChunkWidth(Lod)) + 1.0; };

		// the cube of chunks around the point, before the radius trims it, so a mistyped radius is refused before any work
		double CubeCount = 0.0;
		for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
		{
			const double Side = 2.0 * GetReach(Lod) + 1.0;
			CubeCount += Side * Side * Side;
		}
		if (CubeCount > 4.0 * MaxHashAreaChunks)
		{
			Refuse(FString::Printf(TEXT("%.0f m takes in more than the %d chunks it builds at once. Give a smaller radius."), Radius / 100.0, MaxHashAreaChunks));
			return;
		}

		// near chunks first, then far, each in order of Z, Y and X, so every machine folds the hashes in the same order
		TArray<FAreaChunk> Chunks;
		for (const ERafTerrainLod Lod : { ERafTerrainLod::Near, ERafTerrainLod::Far })
		{
			const FIntVector CenterKey = Grid.GetChunkAt(Center, Lod);
			const int32 Reach = static_cast<int32>(GetReach(Lod));
			for (int32 OffsetZ = -Reach; OffsetZ <= Reach; ++OffsetZ)
			{
				for (int32 OffsetY = -Reach; OffsetY <= Reach; ++OffsetY)
				{
					for (int32 OffsetX = -Reach; OffsetX <= Reach; ++OffsetX)
					{
						const FIntVector Key = CenterKey + FIntVector(OffsetX, OffsetY, OffsetZ);
						if (Grid.GetDistanceToChunk(Center, Key, Lod) <= Radius)
						{
							FAreaChunk& Chunk = Chunks.AddDefaulted_GetRef();
							Chunk.Lod = Lod;
							Chunk.Key = Key;
						}
					}
				}
			}
		}
		if (Chunks.Num() > MaxHashAreaChunks)
		{
			Refuse(FString::Printf(TEXT("%.0f m takes in %d chunks, more than the %d it builds at once. Give a smaller radius."), Radius / 100.0, Chunks.Num(), MaxHashAreaChunks));
			return;
		}

		// painted with the surfaces whatever raf.Biomes.View shows, as raf.World.ChunkHash does, so the paint hashes compare the same thing
		const FRafTerrainChunkLayout Layouts[2] = { Grid.GetLayout(ERafTerrainLod::Near), Grid.GetLayout(ERafTerrainLod::Far) };
		const double StartTime = FPlatformTime::Seconds();
		ParallelFor(Chunks.Num(), [&Chunks, &Field, &Biomes, &Layouts](int32 Index)
		{
			FAreaChunk& Chunk = Chunks[Index];
			const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = FRafTerrainChunks::BuildChunk(*Field, Biomes.Get(), ERafBiomeView::Surfaces, Chunk.Key, Layouts[Chunk.Lod == ERafTerrainLod::Far ? 1 : 0]);
			Chunk.VertexCount = ChunkMesh->Mesh.VertexCount();
			Chunk.TriangleCount = ChunkMesh->Mesh.TriangleCount();
			Chunk.RejectedTriangleCount = ChunkMesh->RejectedTriangleCount;
			Chunk.Hash = ChunkMesh->Hash;
			Chunk.ShadingHash = HashShading(ChunkMesh->Mesh);
			Chunk.PaintHash = ChunkMesh->PaintHash;
			Chunk.BuildSeconds = ChunkMesh->BuildSeconds;
		}, EParallelForFlags::Unbalanced);
		const double WallSeconds = FPlatformTime::Seconds() - StartTime;

		uint32 MeshHash = 0;
		uint32 ShadingHash = 0;
		uint32 PaintHash = 0;
		int32 Counts[2] = { 0, 0 };
		int32 MeshedCounts[2] = { 0, 0 };
		int32 MeshedCount = 0;
		int32 RejectedTriangleCount = 0;
		double MeshedSeconds = 0.0;
		double EmptySeconds = 0.0;
		for (const FAreaChunk& Chunk : Chunks)
		{
			const uint8 Lod = static_cast<uint8>(Chunk.Lod);
			MeshHash = FCrc::MemCrc32(&Lod, sizeof(Lod), MeshHash);
			MeshHash = FCrc::MemCrc32(&Chunk.Key, sizeof(Chunk.Key), MeshHash);
			MeshHash = FCrc::MemCrc32(&Chunk.Hash, sizeof(Chunk.Hash), MeshHash);
			ShadingHash = FCrc::MemCrc32(&Lod, sizeof(Lod), ShadingHash);
			ShadingHash = FCrc::MemCrc32(&Chunk.Key, sizeof(Chunk.Key), ShadingHash);
			ShadingHash = FCrc::MemCrc32(&Chunk.ShadingHash, sizeof(Chunk.ShadingHash), ShadingHash);
			PaintHash = FCrc::MemCrc32(&Lod, sizeof(Lod), PaintHash);
			PaintHash = FCrc::MemCrc32(&Chunk.Key, sizeof(Chunk.Key), PaintHash);
			PaintHash = FCrc::MemCrc32(&Chunk.PaintHash, sizeof(Chunk.PaintHash), PaintHash);

			++Counts[Lod];
			RejectedTriangleCount += Chunk.RejectedTriangleCount;
			if (Chunk.TriangleCount > 0)
			{
				++MeshedCounts[Lod];
				++MeshedCount;
				MeshedSeconds += Chunk.BuildSeconds;
			}
			else
			{
				EmptySeconds += Chunk.BuildSeconds;
			}
		}
		const int32 EmptyCount = Chunks.Num() - MeshedCount;

		// The chunks this machine already has were built by streaming, so their meshes must match these fresh builds. A
		// mismatch means the result depends on how or when a chunk is built. Their paint isn't compared: it shows whatever
		// raf.Biomes.View asks for, and its hash isn't kept.
		int32 ComparedCount = 0;
		TArray<FString> Mismatches;
		if (bWorldTerrain)
		{
			for (FAreaChunk& Chunk : Chunks)
			{
				const FRafTerrainChunks::FChunk* const Existing = Generator->GetChunks().GetMap(Chunk.Lod).Find(Chunk.Key);
				if (Existing && !Existing->bBuilding)
				{
					++ComparedCount;
					Chunk.bHadCopy = true;
					Chunk.CopyHash = Existing->Hash;
					if (Existing->Hash != Chunk.Hash)
					{
						Mismatches.Add(FString::Printf(TEXT("%s (%d, %d, %d)"), Chunk.Lod == ERafTerrainLod::Far ? TEXT("far") : TEXT("near"), Chunk.Key.X, Chunk.Key.Y, Chunk.Key.Z));
					}
				}
			}
		}

		// The builds above filled the layers' caches from several threads at once, and every piece kept must still match
		// a fresh build
		bool bLayersMatch = true;
		const FString LayerText = VerifyLayers(*Field, bLayersMatch);

		const FString Build = FString::Printf(TEXT("%s %s %s"), ANSI_TO_TCHAR(FPlatformProperties::IniPlatformName()), LexToString(FApp::GetBuildConfiguration()), WITH_EDITOR ? TEXT("editor build") : TEXT("game build"));
		const FString Summary = FString::Printf(
			TEXT("seed %d, within %.0f m of X %.0f Y %.0f Z %.0f: %d near chunks, %d with terrain, and %d far, %d with terrain. Mesh hash %08X, shading hash %08X, paint hash %08X. Terrain recipe %08X, %g m chunks with %g m cells, flat shading %s, biomes %s, %s."),
			Seed, Radius / 100.0, Center.X, Center.Y, Center.Z, Counts[0], MeshedCounts[0], Counts[1], MeshedCounts[1], MeshHash, ShadingHash, Biomes.IsValid() ? PaintHash : 0u,
			Recipe.GetHash(), Grid.ChunkSize / 100.0, Grid.CellSize / 100.0, Grid.bFlatShading ? TEXT("on") : TEXT("off"),
			Generator->BiomeLibrary ? *Generator->BiomeLibrary->GetName() : TEXT("none"), *Build);
		const FString Timing = FString::Printf(TEXT("Built in %.1f s; on worker threads the %d with terrain took %.1f ms each, and the %d empty ones %.1f ms each."),
			WallSeconds, MeshedCount, MeshedCount > 0 ? MeshedSeconds * 1000.0 / MeshedCount : 0.0, EmptyCount, EmptyCount > 0 ? EmptySeconds * 1000.0 / EmptyCount : 0.0);

		FString Comparison;
		if (bWorldSeed && !bWorldTerrain)
		{
			Comparison = TEXT(" The generator's terrain settings changed since play started, so the chunks this machine has weren't compared.");
		}
		else if (ComparedCount > 0)
		{
			Comparison = Mismatches.IsEmpty()
				? FString::Printf(TEXT(" The meshes of the %d of them this machine already has match."), ComparedCount)
				: FString::Printf(TEXT(" The meshes of %d of the %d this machine already has differ from their fresh builds: %s. Either a chunk's result depends on how or when it's built, or the code changed after they were built, as with a Live Coding patch."),
					Mismatches.Num(), ComparedCount, *FString::Join(TArrayView<const FString>(Mismatches.GetData(), FMath::Min(Mismatches.Num(), 8)), TEXT(", ")));
		}
		const FString Rejected = RejectedTriangleCount > 0 ? FString::Printf(TEXT(" They refused %d triangles."), RejectedTriangleCount) : FString();

		// The summary, then one line per chunk, without the timings that change from run to run, so two runs of one build
		// compare with a plain diff. Lines end in \n on every platform, so files from two platforms compare too.
		FString List = Summary + TEXT("\n");
		for (const FAreaChunk& Chunk : Chunks)
		{
			List += FString::Printf(TEXT("%s (%d, %d, %d): %d vertices, %d triangles, hash %08X, shading %08X, paint %08X"),
				Chunk.Lod == ERafTerrainLod::Far ? TEXT("far") : TEXT("near"), Chunk.Key.X, Chunk.Key.Y, Chunk.Key.Z, Chunk.VertexCount, Chunk.TriangleCount, Chunk.Hash, Chunk.ShadingHash, Chunk.PaintHash);
			if (Chunk.bHadCopy && Chunk.CopyHash != Chunk.Hash)
			{
				List += FString::Printf(TEXT(", but this machine's copy has hash %08X"), Chunk.CopyHash);
			}
			List += TEXT("\n");
		}

		// named to the millisecond and by machine, since one command line can run several within a second and PIE's
		// windows share the folder
		const int32 PIEInstance = World ? World->GetOutermost()->GetPIEInstanceID() : INDEX_NONE;
		const FString Machine = FString::Printf(TEXT("%s%s"), (World && World->GetNetMode() == NM_Client) ? TEXT("client") : TEXT("host"),
			PIEInstance != INDEX_NONE ? *FString::FromInt(PIEInstance) : TEXT(""));
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("WorldHashes");
		const FString BaseName = FString::Printf(TEXT("HashArea_%s_%s_seed%d"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-%s")), *Machine, Seed);
		FString Path = FPaths::ConvertRelativePathToFull(Directory / (BaseName + TEXT(".txt")));
		for (int32 Suffix = 2; IFileManager::Get().FileExists(*Path); ++Suffix)
		{
			Path = FPaths::ConvertRelativePathToFull(Directory / FString::Printf(TEXT("%s_%d.txt"), *BaseName, Suffix));
		}
		IFileManager::Get().MakeDirectory(*Directory, true);
		const FString ListText = FFileHelper::SaveStringToFile(List, *Path)
			? FString::Printf(TEXT(" Every chunk's hashes are in %s."), *Path)
			: FString::Printf(TEXT(" Couldn't write the list of chunks to %s."), *Path);

		Ar.CategorizedLogf(LogRaf.GetCategoryName(), Mismatches.IsEmpty() && bLayersMatch ? ELogVerbosity::Log : ELogVerbosity::Warning,
			TEXT("%s raf.World.HashArea: %s %s%s%s Layers:%s%s"), MachineTag(World), *Summary, *Timing, *Comparison, *Rejected, *LayerText, *ListText);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice HashAreaCommand(
		TEXT("raf.World.HashArea"),
		TEXT("raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>]: builds every near and far terrain chunk within Radius cm (default 20000) of a point (default: your pawn, or your view without one; without Z, the ground at X Y) from scratch and logs one hash of all their meshes (positions and triangles), one of their shading (normals and UV0) and one of their paint, with build times. Every chunk's hashes go to a file under Saved/WorldHashes. The game waits while it builds. Equal hashes before and after a code change mean the change left the terrain's shape, shading and paint as they were; equal hashes on two machines given the same position mean they build the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&HashArea));

	/** Logs what each layer of this machine's terrain has built and kept */
	void ListLayers(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		if (!Field.IsValid())
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Layers: this world has no world generator with a seed yet."), MachineTag(World));
			return;
		}

		FString Text = FString::Printf(TEXT("%s raf.World.Layers: seed %d, terrain recipe %08X."), MachineTag(World), Field->GetSeed(), Generator->GetRecipe().GetHash());
		for (const IRafWorldLayer* const Layer : Field->GetLayers())
		{
			const FRafLayerStats Stats = Layer->GetStats();
			Text += FString::Printf(TEXT(" %s: %d pieces kept (%.0f KB), %lld built in %.1f ms in all, %lld reads served from the cache, emptied %lld times."),
				Layer->GetName(), Stats.PieceCount, Stats.Bytes / 1024.0, Stats.BuildCount, Stats.BuildSeconds * 1000.0, Stats.HitCount, Stats.EmptiedCount);
		}
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s"), *Text);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice LayersCommand(
		TEXT("raf.World.Layers"),
		TEXT("raf.World.Layers: logs each layer of this machine's terrain: how many pieces it keeps and the memory they take, how many it has built and how long that took on whichever threads built them, how many reads its cache served, and how often the cache was emptied. Also logs the terrain recipe's hash, which every machine should share."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListLayers));

	/** Builds every piece the layers of this machine's terrain keep again from scratch, and logs whether they match */
	void VerifyLayersCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		if (!Field.IsValid())
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Verify: this world has no world generator with a seed yet."), MachineTag(World));
			return;
		}

		bool bAllMatch = true;
		const FString Text = VerifyLayers(*Field, bAllMatch);
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bAllMatch ? ELogVerbosity::Log : ELogVerbosity::Warning, TEXT("%s raf.World.Verify:%s"), MachineTag(World), *Text);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice VerifyCommand(
		TEXT("raf.World.Verify"),
		TEXT("raf.World.Verify: builds every piece the layers of this machine's terrain keep again from scratch, and compares each with the kept one. A mismatch means a piece depends on more than its inputs, such as the thread or the order it was built in, and logs a warning."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&VerifyLayersCommand));
}

#endif // !UE_BUILD_SHIPPING
