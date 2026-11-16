// The world generator's debug views, and its development console commands, which don't exist in shipping builds.

#include "RafWorldDebug.h"
#include "RafBiomeField.h"
#include "RafBiomeLibrary.h"
#include "RafCaveCells.h"
#include "RafCaveGraph.h"
#include "RafCaveSites.h"
#include "RafTerrainChunks.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "RafTerrainNoise.h"
#include "RafVoronoiCell.h"
#include "RafWorldGenerator.h"
#include "Raf.h"
#include "Algo/Sort.h"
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

	TAutoConsoleVariable<int32> CVarDebugCaveGraph(
		TEXT("raf.World.DebugCaveGraph"),
		0,
		TEXT("Draws the exact cave graph within 600 m of the local player's view, through the rock. 1: where the caves look it up, before noise bends it into the tunnels. 2: bent back into the world, along the tunnels. Edges are orange through rock, yellow along hall walls, cyan inside halls and red where cut at Max Reach; junctions are magenta, and sites white, blue when hollow and grey when they gave way. The graph goes on above the ground, where it carves nothing. Found again each time the view moves 40 m."));

	/** How far from the local player's view raf.World.DebugCaves draws the caves */
	constexpr double CaveDebugRadius = 15000.0;

	/** Spacing of the points raf.World.DebugCaves tests */
	constexpr double CaveDebugStep = 600.0;

	/** How far the view moves before raf.World.DebugCaves finds its points again */
	constexpr double CaveDebugRefresh = 4000.0;

	/** How far from the local player's view raf.World.DebugCaveGraph draws the graph */
	constexpr double GraphDebugRadius = 60000.0;

	/** How far the view moves before raf.World.DebugCaveGraph finds the graph again */
	constexpr double GraphDebugRefresh = 4000.0;

	/** Longest piece raf.World.DebugCaveGraph 2 draws a bent edge in */
	constexpr double GraphDebugPiece = 2000.0;

	/** Rounds of the search that bends a graph point back into the world, each one closer */
	constexpr int32 GraphUnbendRounds = 8;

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
	const int32 GraphView = RafWorldDebug::CVarDebugCaveGraph.GetValueOnGameThread();
	if (GraphView > 0)
	{
		DrawCaveGraph(Generator, GraphView);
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

void FRafWorldDebugViews::DrawCaveGraph(const ARafWorldGenerator& Generator, int32 Mode)
{
#if ENABLE_DRAW_DEBUG
	using namespace RafWorldDebug;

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

	// A cell takes a while to build the first time, so the graph is found again only for a new field or view, or once
	// the view has moved on
	if (GraphField.Pin() != Field || GraphMode != Mode || FVector::Dist(ViewLocation, GraphCenter) > GraphDebugRefresh)
	{
		GraphField = Field;
		GraphMode = Mode;
		GraphCenter = ViewLocation;
		GraphLines.Reset();
		GraphPoints.Reset();
		GraphEdgeCount = 0;
		GraphSiteCount = 0;

		const FRafTerrainCaves& Caves = Field->GetCaves();
		const bool bUnbend = Mode >= 2;
		// bent back, the graph around the view's own lookup point is what lands around the view
		const FVector Center = bUnbend ? Caves.GetBentPosition(ViewLocation) : ViewLocation;
		const double Radius = GraphDebugRadius;
		const auto Place = [&Caves, bUnbend](const FVector& Point)
		{
			if (!bUnbend)
			{
				return Point;
			}
			// the world point the caves look Point up from, where X + bend(X) = Point, closer with each round
			FVector Unbent = Point;
			for (int32 Round = 0; Round < GraphUnbendRounds; ++Round)
			{
				Unbent = Point - (Caves.GetBentPosition(Unbent) - Unbent);
			}
			return Unbent;
		};

		// sites a lattice cell's diagonal past the radius can still own edges that pass within it
		const FRafCaveSites& Sites = Caves.GetSites();
		const double Diagonal = FMath::Sqrt(2.0 * FMath::Square(Sites.GetCellSize()) + FMath::Square(Sites.GetCellHeight()));
		TArray<FRafCaveSites::FCellSite> Near;
		bGraphRefused = !Sites.GetSitesWithin(Center, Radius + Diagonal, Near);
		for (const FRafCaveSites::FCellSite& Site : Near)
		{
			if (FVector::Dist(Site.Site.Point, Center) <= Radius)
			{
				++GraphSiteCount;
				const FColor SiteColor = !Site.Site.bHasPoint ? FColor(128, 128, 128) : (Site.Site.bHollow ? FColor::Blue : FColor::White);
				GraphPoints.Add({ Place(Site.Site.Point), SiteColor, 12.0f });
			}
			if (!Site.Site.bHasPoint)
			{
				continue;
			}

			const TSharedRef<const FRafCaveGraph::FNode> Node = Caves.GetGraph().GetNode(Site.Cell);
			for (const FRafCaveGraph::FEdge& Edge : Node->Edges)
			{
				if (FVector::Dist(FMath::ClosestPointOnSegment(Center, Edge.Ends[0], Edge.Ends[1]), Center) > Radius)
				{
					continue;
				}
				++GraphEdgeCount;
				const FColor EdgeColor = Edge.CutEnds != 0 ? FColor::Red : (Edge.HollowCount == 0 ? FColor::Orange : (Edge.HollowCount == 3 ? FColor::Cyan : FColor::Yellow));
				const int32 Pieces = bUnbend ? FMath::Max(1, FMath::CeilToInt32(FVector::Dist(Edge.Ends[0], Edge.Ends[1]) / GraphDebugPiece)) : 1;
				FVector Previous = Place(Edge.Ends[0]);
				for (int32 Piece = 1; Piece <= Pieces; ++Piece)
				{
					const FVector Next = Place(FMath::Lerp(Edge.Ends[0], Edge.Ends[1], static_cast<double>(Piece) / Pieces));
					GraphLines.Add({ Previous, Next, EdgeColor });
					Previous = Next;
				}
				for (int32 End = 0; End < 2; ++End)
				{
					if ((Edge.CutEnds & (1 << End)) == 0)
					{
						GraphPoints.Add({ Place(Edge.Ends[End]), FColor::Magenta, 6.0f });
					}
				}
			}
		}
	}

	for (const FGraphLine& Line : GraphLines)
	{
		DrawDebugLine(World, Line.Start, Line.End, Line.Color, false, -1.0f, SDPG_Foreground, 2.0f);
	}
	for (const FGraphPoint& Point : GraphPoints)
	{
		DrawDebugPoint(World, Point.Position, Point.Size, Point.Color, false, -1.0f, SDPG_Foreground);
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Generator.GetUniqueID()) + 1, 0.0f, FColor::Orange, bGraphRefused
			? FString::Printf(TEXT("%s cave graph: the cave cells are too small to draw %.0f m of them"), MachineTag(World), GraphDebugRadius / 100.0)
			: FString::Printf(TEXT("%s cave graph %s: %d sites and %d edges within %.0f m"), MachineTag(World),
				Mode >= 2 ? TEXT("bent back into the world") : TEXT("where the caves look it up"), GraphSiteCount, GraphEdgeCount, GraphDebugRadius / 100.0));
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

	/** Narrowest and widest near chunks raf.World.HashArea's chunk= takes, in cm: the generator's own Chunk Size range */
	constexpr int32 MinHashAreaChunkSize = 800;
	constexpr int32 MaxHashAreaChunkSize = 12800;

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

			// what the pieces must agree on among themselves, which no rebuild shows; a problem there is a bug in the builds
			TArray<FString> Problems;
			Layer->CheckAgreement(Problems);
			if (!Problems.IsEmpty())
			{
				Text += FString::Printf(TEXT(" Its pieces have %d problems among them, a bug in how they're built: %s."), Problems.Num(),
					*FString::Join(TArrayView<const FString>(Problems.GetData(), FMath::Min(Problems.Num(), 8)), TEXT("; ")));
				bOutAllMatch = false;
			}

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
		int32 ChunkSize = 0;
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
			else if (Arg.StartsWith(TEXT("chunk="), ESearchCase::IgnoreCase))
			{
				const FString Value = Arg.Mid(6);
				const int64 Parsed = IsWholeNumber(Value) ? FCString::Atoi64(*Value) : 0;
				if (Parsed < MinHashAreaChunkSize || Parsed > MaxHashAreaChunkSize)
				{
					Refuse(FString::Printf(TEXT("didn't understand the chunk size '%s'. Give a whole number of cm from %d to %d, the range of the generator's Chunk Size."), *Value, MinHashAreaChunkSize, MaxHashAreaChunkSize));
					return;
				}
				ChunkSize = static_cast<int32>(Parsed);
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
				Refuse(FString::Printf(TEXT("didn't understand '%s'. Use raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>] [chunk=<cm>]"), *Arg));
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

		// The grid play uses; before the generator plays it has none yet, so it's made from the same properties. With
		// chunk=, the same grid with near chunks that wide, rounded down to whole cells, as a level whose generator has
		// that Chunk Size would play.
		const FRafTerrainGrid PlayGrid = Generator->GetGrid().ChunkSize > 0 ? Generator->GetGrid() : FRafTerrainGrid(Generator->ChunkSize, Generator->CellSize, Generator->bFlatShading);
		const FRafTerrainGrid Grid = ChunkSize > 0 ? FRafTerrainGrid(ChunkSize, PlayGrid.CellSize, PlayGrid.bFlatShading) : PlayGrid;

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
			Comparison = Grid.ChunkSize != PlayGrid.ChunkSize
				? TEXT(" Its chunk= makes chunks of another size than this machine plays with, so the chunks this machine has weren't compared.")
				: TEXT(" The generator's terrain settings changed since play started, so the chunks this machine has weren't compared.");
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
		TEXT("raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>] [chunk=<cm>]: builds every near and far terrain chunk within Radius cm (default 20000) of a point (default: your pawn, or your view without one; without Z, the ground at X Y) from scratch and logs one hash of all their meshes (positions and triangles), one of their shading (normals and UV0) and one of their paint, with build times. With chunk=, near chunks are that wide instead of the generator's Chunk Size, as in a level that sets it so. Every chunk's hashes go to a file under Saved/WorldHashes. The game waits while it builds. Equal hashes before and after a code change mean the change left the terrain's shape, shading and paint as they were; equal hashes on two machines given the same position mean they build the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&HashArea));

	/** Half the side of the cube raf.World.CompareCaves samples when none is given */
	constexpr double DefaultCompareRadius = 15000.0;

	/** Spacing of raf.World.CompareCaves's samples when none is given */
	constexpr double DefaultCompareStep = 400.0;

	/** Smallest spacing raf.World.CompareCaves takes */
	constexpr double MinCompareStep = 10.0;

	/** Most samples raf.World.CompareCaves takes, so a mistyped size doesn't freeze the game for minutes */
	constexpr int64 MaxCompareSamples = 8000000;

	/** Most samples along each side of the blocks raf.World.CompareCaves gathers the caves for, each block on a worker thread */
	constexpr int32 CompareBlock = 8;

	/**
	 *  Widest a block reaches, in cm, so the caves it gathers stay about a chunk's worth however far apart the samples
	 *  are: with a larger step, blocks hold fewer samples
	 */
	constexpr double CompareBlockReach = 3200.0;

	/** Most blocks raf.World.CompareCaves gathers the caves for, each gather reading a few dozen cave cells */
	constexpr int64 MaxCompareBlocks = 200000;

	/** Where raf.World.CompareCaves's bins of distance to the wall begin, in cm; the last ends at FRafTerrainCaves::GraphTunnelCap */
	constexpr double CompareBinStarts[] = { 0.0, 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0 };
	constexpr int32 CompareBinCount = UE_ARRAY_COUNT(CompareBinStarts);

	/** What raf.World.CompareCaves counts, for one block and then for all */
	struct FCompareTally
	{
		/** Samples where the caves can be, below where they begin */
		int64 Samples = 0;

		/** Samples inside the caves by the five nearest sites (old), by the exact graph (new), and by both */
		int64 OldCave = 0;
		int64 NewCave = 0;
		int64 BothCave = 0;

		/** Samples one of the two found no caves at although the other did, left out of everything else */
		int64 OneFar = 0;

		/** Blocks, and their samples, the exact graph couldn't be gathered for, left out of everything else */
		int64 UngatheredBlocks = 0;
		int64 UngatheredSamples = 0;

		/** By the new distance's part, tunnels then halls: samples either puts inside the caves, and those the two disagree on */
		int64 EitherCave[2] = { 0, 0 };
		int64 Disagree[2] = { 0, 0 };

		/** By part and by bin of the new distance to the wall: |old - new| in meters, and the samples the two disagree on */
		TArray<float> Differences[2][CompareBinCount];
		int64 BinDisagree[2][CompareBinCount] = {};

		/**
		 *  Seconds each took on its worker thread: gathering a block's cells (old) or graph (new), each with the layers it
		 *  reads already built, and evaluating its samples. FirstGatherSeconds is the new way's first gather, which builds
		 *  the cave cells and graph it needs, or waits for the threads building them.
		 */
		double OldGatherSeconds = 0.0;
		double OldEvaluateSeconds = 0.0;
		double FirstGatherSeconds = 0.0;
		double NewGatherSeconds = 0.0;
		double NewEvaluateSeconds = 0.0;
	};

	/** Returns a sentence per bin of Tally for part Term, whose differences must be sorted */
	FString DescribeCompareBins(const FCompareTally& Tally, int32 Term)
	{
		FString Text;
		for (int32 Bin = 0; Bin < CompareBinCount; ++Bin)
		{
			const double Low = CompareBinStarts[Bin] / 100.0;
			const double High = (Bin + 1 < CompareBinCount ? CompareBinStarts[Bin + 1] : FRafTerrainCaves::GraphTunnelCap) / 100.0;
			const TArray<float>& Differences = Tally.Differences[Term][Bin];
			const int32 Count = Differences.Num();
			if (Count == 0)
			{
				Text += FString::Printf(TEXT(" %g-%g m: none."), Low, High);
				continue;
			}
			const auto Share = [&Differences, Count](double Fraction) { return Differences[FMath::Clamp(static_cast<int32>(Fraction * Count), 0, Count - 1)]; };
			Text += FString::Printf(TEXT(" %g-%g m: %d samples, |old - new| median %.2f m, 90%% %.2f m, 99%% %.2f m, at most %.2f m, cave or rock differs on %.1f%%."),
				Low, High, Count, Share(0.5), Share(0.9), Share(0.99), Differences.Last(), 100.0 * Tally.BinDisagree[Term][Bin] / Count);
		}
		return Text;
	}

	/**
	 *  Samples the caves on a grid in a cube around a point two ways, with the distance the terrain uses (from the five
	 *  sites nearest each point) and with the exact cave graph's, and logs how much they differ: where each finds caves,
	 *  where they disagree, and how far apart their distances are by how near the wall the exact one says a point is,
	 *  for tunnels and halls apart. It's the measurement the user decides phase 4's terrain change on. It works on a
	 *  terrain field of its own, like raf.World.HashArea, and then checks every piece that field's layers kept.
	 */
	void CompareCaves(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const auto Refuse = [World, &Ar](const FString& Reason)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.CompareCaves: %s"), MachineTag(World), *Reason);
		};

		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		if (!Generator)
		{
			Refuse(TEXT("this world has no world generator."));
			return;
		}

		int32 Seed = 0;
		double Step = DefaultCompareStep;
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
			else if (Arg.StartsWith(TEXT("step="), ESearchCase::IgnoreCase))
			{
				const FString Value = Arg.Mid(5);
				Step = IsNumber(Value) ? FCString::Atod(*Value) : 0.0;
				if (!FMath::IsFinite(Step) || Step < MinCompareStep || Step > MaxHashAreaNumber)
				{
					Refuse(FString::Printf(TEXT("didn't understand the step '%s'. Give a spacing in cm of at least %.0f."), *Value, MinCompareStep));
					return;
				}
			}
			else if (IsNumber(Arg) && Numbers.Num() < 4)
			{
				const double Number = FCString::Atod(*Arg);
				if (!FMath::IsFinite(Number) || FMath::Abs(Number) > MaxHashAreaNumber)
				{
					Refuse(FString::Printf(TEXT("%s is too big. Keep the size and the position within %.0f cm."), *Arg, MaxHashAreaNumber));
					return;
				}
				Numbers.Add(Number);
			}
			else
			{
				Refuse(FString::Printf(TEXT("didn't understand '%s'. Use raf.World.CompareCaves [Radius [X Y [Z]]] [seed=<Seed>] [step=<cm>]"), *Arg));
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
		const double Radius = Numbers.IsEmpty() ? DefaultCompareRadius : Numbers[0];
		if (Radius < 0.0)
		{
			Refuse(TEXT("the size can't be negative."));
			return;
		}
		if (Numbers.Num() == 2)
		{
			Refuse(TEXT("give both X and Y, or neither."));
			return;
		}

		// a field of its own, as raf.World.HashArea builds on, so its layers start empty and share nothing with streaming
		const FRafTerrainGrid Grid = Generator->GetGrid().ChunkSize > 0 ? Generator->GetGrid() : FRafTerrainGrid(Generator->ChunkSize, Generator->CellSize, Generator->bFlatShading);
		const FRafWorldRecipe Recipe(Seed, Generator->Terrain, Grid);
		const TSharedRef<const FRafTerrainField> Field = MakeShared<const FRafTerrainField>(Recipe);
		const FRafTerrainSettings& Settings = Field->GetSettings();
		if (!Settings.bCaves)
		{
			Refuse(TEXT("the generator's terrain has Caves off."));
			return;
		}

		FVector Center;
		if (Numbers.Num() >= 3)
		{
			Center.X = Numbers[1];
			Center.Y = Numbers[2];
			// without a height, the cube's top where the caves begin under X Y
			const double CavesTop = Field->GetGroundHeight(Center.X, Center.Y) - (static_cast<double>(Settings.CaveMinDepth) - Settings.CaveEndLength);
			Center.Z = Numbers.Num() >= 4 ? Numbers[3] : CavesTop - Radius;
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
				Refuse(TEXT("no local player, so give a position: raf.World.CompareCaves <Radius> <X> <Y> [<Z>]"));
				return;
			}
		}

		// a side of more than MaxCompareSamples' cube root fails either way, and checking it first keeps the cube from overflowing
		// a side of more than MaxCompareSamples' cube root fails either way, and checking it first keeps the cube from overflowing
		const int64 PerSide = FMath::FloorToInt64(2.0 * Radius / Step) + 1;
		if (PerSide > 1000000 || PerSide * PerSide * PerSide > MaxCompareSamples)
		{
			Refuse(FString::Printf(TEXT("a %.0f m cube every %g m takes more than the %lld samples it takes at once. Give a smaller size or a larger step."), 2.0 * Radius / 100.0, Step / 100.0, MaxCompareSamples));
			return;
		}
		const int32 Side = static_cast<int32>(PerSide);
		const int32 BlockSide = FMath::Clamp(FMath::FloorToInt32(CompareBlockReach / Step) + 1, 1, CompareBlock);
		const int32 Blocks = FMath::DivideAndRoundUp(Side, BlockSide);
		if (static_cast<int64>(Blocks) * Blocks * Blocks > MaxCompareBlocks)
		{
			Refuse(FString::Printf(TEXT("samples %g m apart in a %.0f m cube take more than the %lld blocks it gathers the caves for at once. Give a smaller size or a smaller step."), Step / 100.0, 2.0 * Radius / 100.0, MaxCompareBlocks));
			return;
		}
		const FVector Origin = Center - FVector(Radius);

		TArray<FCompareTally> Tallies;
		Tallies.SetNum(Blocks * Blocks * Blocks);
		const double StartTime = FPlatformTime::Seconds();
		ParallelFor(Tallies.Num(), [&Tallies, &Field, Blocks, BlockSide, Side, Step, &Origin](int32 BlockIndex)
		{
			FCompareTally& Tally = Tallies[BlockIndex];
			const FIntVector First(BlockIndex % Blocks * BlockSide, BlockIndex / Blocks % Blocks * BlockSide, BlockIndex / (Blocks * Blocks) * BlockSide);
			const FIntVector Count(FMath::Min(BlockSide, Side - First.X), FMath::Min(BlockSide, Side - First.Y), FMath::Min(BlockSide, Side - First.Z));
			const auto GetPoint = [&Origin, &First, Step](int32 X, int32 Y, int32 Z) { return Origin + Step * FVector(First.X + X, First.Y + Y, First.Z + Z); };
			const FVector Min = GetPoint(0, 0, 0);
			const FVector Max = GetPoint(Count.X - 1, Count.Y - 1, Count.Z - 1);

			TArray<double> Grounds;
			Grounds.SetNum(Count.X * Count.Y);
			for (int32 Y = 0; Y < Count.Y; ++Y)
			{
				for (int32 X = 0; X < Count.X; ++X)
				{
					const FVector Column = GetPoint(X, Y, 0);
					Grounds[X + Count.X * Y] = Field->GetGroundHeight(Column.X, Column.Y);
				}
			}

			// Each way's gathering and evaluating timed apart. Each way gathers twice: the first time builds the cave
			// sites, cells and graph the block needs, or waits for the threads building them, and the second is what a
			// block costs with them built, as it would in play.
			const int32 SampleCount = Count.X * Count.Y * Count.Z;
			TArray<double> Old;
			TArray<double> New;
			TArray<ERafCaveTerm> Terms;
			Old.SetNum(SampleCount);
			New.SetNum(SampleCount);
			Terms.SetNum(SampleCount);
			FRafTerrainField::FCaveCells Cells;
			Field->GatherCaveCells(Min, Max, Cells);
			double Time = FPlatformTime::Seconds();
			Field->GatherCaveCells(Min, Max, Cells);
			Tally.OldGatherSeconds = FPlatformTime::Seconds() - Time;
			Time = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < SampleCount; ++Index)
			{
				const int32 X = Index % Count.X;
				const int32 Y = Index / Count.X % Count.Y;
				Old[Index] = Field->GetCaveDistance(GetPoint(X, Y, Index / (Count.X * Count.Y)), Grounds[X + Count.X * Y], &Cells);
			}
			Tally.OldEvaluateSeconds = FPlatformTime::Seconds() - Time;
			FRafTerrainField::FCaveGraphCells Graph;
			Time = FPlatformTime::Seconds();
			Field->GatherCaveGraph(Min, Max, Graph);
			Tally.FirstGatherSeconds = FPlatformTime::Seconds() - Time;
			Time = FPlatformTime::Seconds();
			Field->GatherCaveGraph(Min, Max, Graph);
			Tally.NewGatherSeconds = FPlatformTime::Seconds() - Time;
			if (!Graph.bGathered)
			{
				// left out of every figure, times included
				Tally = FCompareTally();
				Tally.UngatheredBlocks = 1;
				Tally.UngatheredSamples = SampleCount;
				return;
			}
			Time = FPlatformTime::Seconds();
			for (int32 Index = 0; Index < SampleCount; ++Index)
			{
				const int32 X = Index % Count.X;
				const int32 Y = Index / Count.X % Count.Y;
				New[Index] = Field->GetGraphCaveDistance(GetPoint(X, Y, Index / (Count.X * Count.Y)), Grounds[X + Count.X * Y], Graph, &Terms[Index]);
			}
			Tally.NewEvaluateSeconds = FPlatformTime::Seconds() - Time;

			for (int32 Index = 0; Index < SampleCount; ++Index)
			{
				constexpr double Far = FRafTerrainField::FarFromCaves;
				if (Old[Index] >= Far || New[Index] >= Far)
				{
					Tally.OneFar += (Old[Index] >= Far) != (New[Index] >= Far) ? 1 : 0;
					continue;
				}
				++Tally.Samples;
				const bool bOldCave = Old[Index] < 0.0;
				const bool bNewCave = New[Index] < 0.0;
				Tally.OldCave += bOldCave ? 1 : 0;
				Tally.NewCave += bNewCave ? 1 : 0;
				Tally.BothCave += bOldCave && bNewCave ? 1 : 0;
				const int32 Term = Terms[Index] == ERafCaveTerm::Hall ? 1 : 0;
				Tally.EitherCave[Term] += bOldCave || bNewCave ? 1 : 0;
				Tally.Disagree[Term] += bOldCave != bNewCave ? 1 : 0;

				const double Wall = FMath::Abs(New[Index]);
				if (Wall < FRafTerrainCaves::GraphTunnelCap)
				{
					int32 Bin = CompareBinCount - 1;
					while (Bin > 0 && Wall < CompareBinStarts[Bin])
					{
						--Bin;
					}
					Tally.Differences[Term][Bin].Add(static_cast<float>(FMath::Abs(Old[Index] - New[Index]) / 100.0));
					Tally.BinDisagree[Term][Bin] += bOldCave != bNewCave ? 1 : 0;
				}
			}
		}, EParallelForFlags::Unbalanced);
		const double WallSeconds = FPlatformTime::Seconds() - StartTime;

		// added up in block order, so every run reads the same
		FCompareTally Total;
		for (FCompareTally& Tally : Tallies)
		{
			Total.Samples += Tally.Samples;
			Total.OldCave += Tally.OldCave;
			Total.NewCave += Tally.NewCave;
			Total.BothCave += Tally.BothCave;
			Total.OneFar += Tally.OneFar;
			Total.UngatheredBlocks += Tally.UngatheredBlocks;
			Total.UngatheredSamples += Tally.UngatheredSamples;
			Total.OldGatherSeconds += Tally.OldGatherSeconds;
			Total.OldEvaluateSeconds += Tally.OldEvaluateSeconds;
			Total.FirstGatherSeconds += Tally.FirstGatherSeconds;
			Total.NewGatherSeconds += Tally.NewGatherSeconds;
			Total.NewEvaluateSeconds += Tally.NewEvaluateSeconds;
			for (int32 Term = 0; Term < 2; ++Term)
			{
				Total.EitherCave[Term] += Tally.EitherCave[Term];
				Total.Disagree[Term] += Tally.Disagree[Term];
				for (int32 Bin = 0; Bin < CompareBinCount; ++Bin)
				{
					Total.Differences[Term][Bin].Append(MoveTemp(Tally.Differences[Term][Bin]));
					Total.BinDisagree[Term][Bin] += Tally.BinDisagree[Term][Bin];
				}
			}
		}
		for (int32 Term = 0; Term < 2; ++Term)
		{
			for (int32 Bin = 0; Bin < CompareBinCount; ++Bin)
			{
				Algo::Sort(Total.Differences[Term][Bin]);
			}
		}

		bool bLayersMatch = true;
		FString LayerText = VerifyLayers(*Field, bLayersMatch);
		for (const IRafWorldLayer* const Layer : Field->GetLayers())
		{
			const FString Details = Layer->GetDetails();
			if (!Details.IsEmpty())
			{
				LayerText += FString::Printf(TEXT(" %s: %s"), Layer->GetName(), *Details);
			}
		}

		const int64 SampleTotal = PerSide * PerSide * PerSide;
		const int64 BlockTotal = static_cast<int64>(Blocks) * Blocks * Blocks;
		const int64 Evaluated = SampleTotal - Total.UngatheredSamples;
		const int64 Either = Total.EitherCave[0] + Total.EitherCave[1];
		const int64 Disagree = Total.Disagree[0] + Total.Disagree[1];
		const auto Percent = [](int64 Part, int64 Whole) { return Whole > 0 ? 100.0 * Part / Whole : 0.0; };
		const auto Micros = [](double Seconds, int64 Count) { return Count > 0 ? Seconds * 1.0e6 / Count : 0.0; };
		const int64 GatheredBlocks = BlockTotal - Total.UngatheredBlocks;
		const FString OneFar = Total.OneFar > 0 ? FString::Printf(TEXT(" At %lld samples one of them found no caves where the other did; they're left out."), Total.OneFar) : FString();
		const FString Ungathered = Total.UngatheredBlocks > 0
			? FString::Printf(TEXT(" The exact graph couldn't be gathered for %lld of the %lld blocks (see the warning above), so their %lld samples are left out."), Total.UngatheredBlocks, BlockTotal, Total.UngatheredSamples)
			: FString();

		// the layers the first gathers built, each timed without the earlier layers it read, so they add up
		const FRafLayerStats CellStats = Field->GetCaves().GetCells().GetStats();
		const FRafLayerStats GraphStats = Field->GetCaves().GetGraph().GetStats();
		const FString Timing = FString::Printf(TEXT("Took %.1f s. On worker threads, evaluating a sample took the old %.2f us and the new %.2f us, and gathering a block of up to %d samples took the old %.2f us and the new %.2f us with the layers it reads built. Building those the first time took %.1f ms for %lld cells and %.1f ms for %lld graph nodes, and %lld reads waited %.1f ms in all for another thread's build of them (%.1f ms of first gathers in all)."),
			WallSeconds, Micros(Total.OldEvaluateSeconds, Evaluated), Micros(Total.NewEvaluateSeconds, Evaluated), BlockSide * BlockSide * BlockSide,
			Micros(Total.OldGatherSeconds, GatheredBlocks), Micros(Total.NewGatherSeconds, GatheredBlocks), CellStats.BuildSeconds * 1000.0, CellStats.BuildCount,
			GraphStats.BuildSeconds * 1000.0, GraphStats.BuildCount, CellStats.WaitCount + GraphStats.WaitCount, (CellStats.WaitSeconds + GraphStats.WaitSeconds) * 1000.0,
			Total.FirstGatherSeconds * 1000.0);
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bLayersMatch && Total.UngatheredBlocks == 0 ? ELogVerbosity::Log : ELogVerbosity::Warning,
			TEXT("%s raf.World.CompareCaves: seed %d, a %.0f m cube around X %.0f Y %.0f Z %.0f every %g m: %lld samples where the caves can be, of %lld. Inside the caves: %.2f%% by the five nearest sites (old), %.2f%% by the exact graph (new), %.2f%% by both. They disagree on %.2f%% of the samples either puts inside the caves: %.2f%% where tunnels decide (of %lld) and %.2f%% where halls do (of %lld).%s%s %s Terrain recipe %08X. Layers:%s"),
			MachineTag(World), Seed, 2.0 * Radius / 100.0, Center.X, Center.Y, Center.Z, Step / 100.0, Total.Samples, SampleTotal,
			Percent(Total.OldCave, Total.Samples), Percent(Total.NewCave, Total.Samples), Percent(Total.BothCave, Total.Samples),
			Percent(Disagree, Either), Percent(Total.Disagree[0], Total.EitherCave[0]), Total.EitherCave[0], Percent(Total.Disagree[1], Total.EitherCave[1]), Total.EitherCave[1],
			*OneFar, *Ungathered, *Timing, Recipe.GetHash(), *LayerText);
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.CompareCaves: where tunnels decide, by the new distance to the wall:%s"), MachineTag(World), *DescribeCompareBins(Total, 0));
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.CompareCaves: where halls decide, by the new distance to the wall:%s"), MachineTag(World), *DescribeCompareBins(Total, 1));
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CompareCavesCommand(
		TEXT("raf.World.CompareCaves"),
		TEXT("raf.World.CompareCaves [Radius [X Y [Z]]] [seed=<Seed>] [step=<cm>]: samples the caves every step cm (default 400) in a cube reaching Radius cm (default 15000) from a point (default: your pawn, or your view without one; without Z, the cube's top where the caves begin under X Y), with the distance the terrain uses, from the five sites nearest each point, and with the exact cave graph's. Logs where each finds caves, the share of samples they disagree on, and how far apart their distances are by how near the wall the exact one puts a sample, for tunnels and halls apart, then checks the pieces its layers kept as raf.World.Verify does. The game waits while it samples."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&CompareCaves));

	/** One layout of sites raf.World.TestCaveCells checks the cell clipper on */
	struct FClipperCase
	{
		/** Name for the log */
		const TCHAR* Name = TEXT("");

		/** Lattice spacing along each axis, in cm */
		FVector Spacing = FVector::ZeroVector;

		/** Sites from -Reach to Reach lattice cells along each axis */
		FIntVector Reach = FIntVector::ZeroValue;

		/** How far a site moves from its lattice point, as a share of the spacing: 0 for a perfect lattice, where every vertex is a tie */
		double Jitter = 0.0;

		/** Whether the moves snap to three steps, so that ties happen by chance */
		bool bCoarse = false;

		/** Each cell's volume when it's known, else 0 */
		double Volume = 0.0;
	};

	/** Returns the volume of a cell in canonical form, from the fans of its faces around its site */
	double GetCellVolume(const FVector& Own, const TArray<FRafVoronoiCell::FSite>& Neighbours, const TArray<FRafVoronoiCell::FVertex>& Vertices)
	{
		double Volume = 0.0;
		for (int32 Face = 0; Face < Neighbours.Num(); ++Face)
		{
			// the face's vertices, each linking the neighbour after this one to the next, so they can be walked in order
			TMap<int32, TPair<int32, FVector>> Next;
			for (const FRafVoronoiCell::FVertex& Vertex : Vertices)
			{
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					if (Vertex.Neighbours[Corner] == Face)
					{
						Next.Add(Vertex.Neighbours[(Corner + 1) % 3], TPair<int32, FVector>(Vertex.Neighbours[(Corner + 2) % 3], Vertex.Position));
					}
				}
			}
			if (Next.Num() < 3)
			{
				continue;
			}
			TArray<FVector> Ring;
			const int32 Start = Next.CreateConstIterator().Key();
			int32 At = Start;
			for (int32 Step = 0; Step <= Next.Num(); ++Step)
			{
				const TPair<int32, FVector>* const Link = Next.Find(At);
				if (!Link)
				{
					break;
				}
				Ring.Add(Link->Value - Own);
				At = Link->Key;
				if (At == Start)
				{
					break;
				}
			}
			double FaceVolume = 0.0;
			for (int32 Index = 1; Index + 1 < Ring.Num(); ++Index)
			{
				FaceVolume += FVector::DotProduct(Ring[0], FVector::CrossProduct(Ring[Index], Ring[Index + 1]));
			}
			Volume += FMath::Abs(FaceVolume) / 6.0;
		}
		return Volume;
	}

	/** Returns whether two canonical cells are the same, to the bit */
	bool IsSameCanonical(const TArray<FRafVoronoiCell::FSite>& NeighboursA, const TArray<FRafVoronoiCell::FVertex>& VerticesA,
		const TArray<FRafVoronoiCell::FSite>& NeighboursB, const TArray<FRafVoronoiCell::FVertex>& VerticesB)
	{
		if (NeighboursA.Num() != NeighboursB.Num() || VerticesA.Num() != VerticesB.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < NeighboursA.Num(); ++Index)
		{
			if (NeighboursA[Index].Id != NeighboursB[Index].Id || NeighboursA[Index].Position != NeighboursB[Index].Position)
			{
				return false;
			}
		}
		for (int32 Index = 0; Index < VerticesA.Num(); ++Index)
		{
			const FRafVoronoiCell::FVertex& A = VerticesA[Index];
			const FRafVoronoiCell::FVertex& B = VerticesB[Index];
			if (A.Neighbours[0] != B.Neighbours[0] || A.Neighbours[1] != B.Neighbours[1] || A.Neighbours[2] != B.Neighbours[2] || A.Position != B.Position)
			{
				return false;
			}
		}
		return true;
	}

	/**
	 *  Checks the exact cell clipper (FRafVoronoiCell) on layouts of sites that tie everywhere and on jittered ones:
	 *  that a cell comes out the same whatever order its sites come in, that it's closed, that no site lies inside a
	 *  vertex's sphere, that its volume is right where that's known, and that cells sharing a vertex agree on it.
	 */
	void TestCaveCells(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const FClipperCase Cases[] = {
			{ TEXT("cubic lattice"), FVector(1000.0), FIntVector(3, 3, 3), 0.0, false, 1.0e9 },
			{ TEXT("flat lattice"), FVector(2000.0, 2000.0, 1000.0), FIntVector(3, 3, 4), 0.0, false, 4.0e9 },
			{ TEXT("coarse jitter"), FVector(1000.0), FIntVector(3, 3, 3), 0.5, true, 0.0 },
			{ TEXT("cave lattice"), FVector(57600.0, 57600.0, 28800.0), FIntVector(3, 3, 5), FRafCaveSites::CellJitter, false, 0.0 }
		};
		constexpr uint64 TestSeed = 0x5EEDC0DEull;

		bool bAllPassed = true;
		for (const FClipperCase& Case : Cases)
		{
			TArray<FRafVoronoiCell::FSite> Sites;
			for (int32 Z = -Case.Reach.Z; Z <= Case.Reach.Z; ++Z)
			{
				for (int32 Y = -Case.Reach.Y; Y <= Case.Reach.Y; ++Y)
				{
					for (int32 X = -Case.Reach.X; X <= Case.Reach.X; ++X)
					{
						FRafVoronoiCell::FSite& Site = Sites.AddDefaulted_GetRef();
						Site.Id = FInt64Vector(X, Y, Z);
						FVector Offset = FVector::ZeroVector;
						if (Case.Jitter > 0.0)
						{
							const uint64 Hash = RafTerrainNoise::HashPoint(TestSeed, X, Y, Z);
							for (int32 Axis = 0; Axis < 3; ++Axis)
							{
								double Unit = static_cast<double>((Hash >> (21 * Axis)) & 0x1FFFFF) / 2097152.0;
								Unit = Case.bCoarse ? FMath::FloorToDouble(Unit * 3.0) * 0.5 : Unit;
								Offset[Axis] = 0.5 + Case.Jitter * (Unit - 0.5);
							}
						}
						Site.Position = (FVector(X, Y, Z) + Offset) * Case.Spacing;
					}
				}
			}

			// the cells of the middle 27 sites, each with every other site, in three orders
			const double Bound = 20.0 * Case.Spacing.GetMax();
			using FCanonicalCell = TPair<TArray<FRafVoronoiCell::FSite>, TArray<FRafVoronoiCell::FVertex>>;
			TMap<FInt64Vector, FCanonicalCell> Cells;
			int32 TieCount = 0;
			int32 ErrorCount = 0;
			int32 OrderCount = 0;
			int32 OpenCount = 0;
			int32 EulerCount = 0;
			int32 VolumeCount = 0;
			int32 SphereCount = 0;
			for (const FRafVoronoiCell::FSite& Own : Sites)
			{
				if (FMath::Abs(Own.Id.X) > 1 || FMath::Abs(Own.Id.Y) > 1 || FMath::Abs(Own.Id.Z) > 1)
				{
					continue;
				}
				TArray<FRafVoronoiCell::FSite> Others;
				for (const FRafVoronoiCell::FSite& Site : Sites)
				{
					if (Site.Id != Own.Id)
					{
						Others.Add(Site);
					}
				}

				TArray<FRafVoronoiCell::FSite> FirstNeighbours;
				TArray<FRafVoronoiCell::FVertex> FirstVertices;
				bool bOrderDiffers = false;
				bool bClipperError = false;
				for (int32 Order = 0; Order < 3; ++Order)
				{
					// nearest first, farthest first, and highest ID first
					Others.Sort([&Own, Order](const FRafVoronoiCell::FSite& A, const FRafVoronoiCell::FSite& B)
					{
						const double DistanceA = FVector::DistSquared(A.Position, Own.Position);
						const double DistanceB = FVector::DistSquared(B.Position, Own.Position);
						if (Order == 2 || DistanceA == DistanceB)
						{
							return FRafVoronoiCell::IsIdLess(B.Id, A.Id);
						}
						return Order == 0 ? DistanceA < DistanceB : DistanceA > DistanceB;
					});
					FRafVoronoiCell Clipper;
					Clipper.Reset(Own, Bound);
					for (const FRafVoronoiCell::FSite& Site : Others)
					{
						Clipper.Clip(Site);
					}
					bClipperError = bClipperError || Clipper.GetErrorCount() > 0;
					TArray<FRafVoronoiCell::FSite> Neighbours;
					TArray<FRafVoronoiCell::FVertex> Vertices;
					Clipper.GetCanonical(Neighbours, Vertices);
					if (Order == 0)
					{
						TieCount += Clipper.GetTieCount();
						OpenCount += Clipper.HasVirtualNeighbour() ? 1 : 0;
						FirstNeighbours = Neighbours;
						FirstVertices = Vertices;
					}
					else if (!IsSameCanonical(FirstNeighbours, FirstVertices, Neighbours, Vertices))
					{
						bOrderDiffers = true;
					}
				}
				OrderCount += bOrderDiffers ? 1 : 0;
				ErrorCount += bClipperError ? 1 : 0;

				// closed: a cell with F faces and three faces at every vertex has 2F - 4 vertices
				EulerCount += FirstVertices.Num() != 2 * FirstNeighbours.Num() - 4 ? 1 : 0;
				if (Case.Volume > 0.0 && !FMath::IsNearlyEqual(GetCellVolume(Own.Position, FirstNeighbours, FirstVertices), Case.Volume, Case.Volume * 1.0e-9))
				{
					++VolumeCount;
				}
				bool bSiteInside = false;
				for (int32 VertexIndex = 0; VertexIndex < FirstVertices.Num() && !bSiteInside; ++VertexIndex)
				{
					const FVector& Position = FirstVertices[VertexIndex].Position;
					const double OwnSquared = FVector::DistSquared(Position, Own.Position);
					for (int32 SiteIndex = 0; SiteIndex < Others.Num() && !bSiteInside; ++SiteIndex)
					{
						bSiteInside = FVector::DistSquared(Position, Others[SiteIndex].Position) < OwnSquared * (1.0 - 1.0e-9) - 1.0e-6;
					}
				}
				SphereCount += bSiteInside ? 1 : 0;
				Cells.Add(Own.Id, FCanonicalCell(MoveTemp(FirstNeighbours), MoveTemp(FirstVertices)));
			}

			// cells that share a vertex agree on it: the same four sites at the same position, to the bit
			int32 SharedCount = 0;
			int32 DisagreeCount = 0;
			for (const auto& Pair : Cells)
			{
				const TArray<FRafVoronoiCell::FSite>& Neighbours = Pair.Value.Key;
				for (const FRafVoronoiCell::FVertex& Vertex : Pair.Value.Value)
				{
					for (int32 Corner = 0; Corner < 3; ++Corner)
					{
						const auto* const Other = Cells.Find(Neighbours[Vertex.Neighbours[Corner]].Id);
						if (!Other)
						{
							continue;
						}
						++SharedCount;
						const FInt64Vector Wanted[3] = { Pair.Key, Neighbours[Vertex.Neighbours[(Corner + 1) % 3]].Id, Neighbours[Vertex.Neighbours[(Corner + 2) % 3]].Id };
						bool bFound = false;
						for (const FRafVoronoiCell::FVertex& OtherVertex : Other->Value)
						{
							int32 Matched = 0;
							for (const FInt64Vector& Id : Wanted)
							{
								for (const int32 OtherCorner : OtherVertex.Neighbours)
								{
									Matched += Other->Key[OtherCorner].Id == Id ? 1 : 0;
								}
							}
							if (Matched == 3)
							{
								bFound = OtherVertex.Position == Vertex.Position;
								break;
							}
						}
						DisagreeCount += bFound ? 0 : 1;
					}
				}
			}

			const bool bPassed = ErrorCount == 0 && OrderCount == 0 && OpenCount == 0 && EulerCount == 0 && VolumeCount == 0 && SphereCount == 0 && DisagreeCount == 0;
			bAllPassed = bAllPassed && bPassed;
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), bPassed ? ELogVerbosity::Log : ELogVerbosity::Warning,
				TEXT("%s raf.World.TestCaveCells: %s: %s. %d cells of %d sites, %d exact ties broken by ID. Cells that came out differently in another order: %d; still open: %d; not closed: %d; with the wrong volume: %d; with a site inside a vertex's sphere: %d; with a clipper error (a flat or inside-out vertex, or a site that cut every vertex) in any order: %d. Of the %d times a vertex is shared between them, %d disagree."),
				MachineTag(World), Case.Name, bPassed ? TEXT("passed") : TEXT("FAILED"), Cells.Num(), Sites.Num(), TieCount, OrderCount, OpenCount, EulerCount, VolumeCount, SphereCount, ErrorCount, SharedCount, DisagreeCount);
		}
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bAllPassed ? ELogVerbosity::Log : ELogVerbosity::Warning, TEXT("%s raf.World.TestCaveCells: %s"), MachineTag(World),
			bAllPassed ? TEXT("every case passed.") : TEXT("a case FAILED; see above."));
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice TestCaveCellsCommand(
		TEXT("raf.World.TestCaveCells"),
		TEXT("raf.World.TestCaveCells: checks the exact cell clipper the cave cells come from on lattices where every vertex is a tie, on coarse jitter where ties come by chance, and on jittered sites like the caves': that each cell comes out the same in three insertion orders, is closed, has no site inside a vertex's sphere and the right volume where that's known, and that cells sharing a vertex agree on it to the bit. Logs one line per case."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&TestCaveCells));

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
			const FString Details = Layer->GetDetails();
			Text += FString::Printf(TEXT(" %s: %d pieces kept (%.0f KB), %lld built in %.1f ms of their own in all, %lld reads served from the cache, %lld that waited %.1f ms in all for another thread's build, emptied %lld times.%s%s"),
				Layer->GetName(), Stats.PieceCount, Stats.Bytes / 1024.0, Stats.BuildCount, Stats.BuildSeconds * 1000.0, Stats.HitCount, Stats.WaitCount, Stats.WaitSeconds * 1000.0,
				Stats.EmptiedCount, Details.IsEmpty() ? TEXT("") : TEXT(" "), *Details);
		}
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s"), *Text);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice LayersCommand(
		TEXT("raf.World.Layers"),
		TEXT("raf.World.Layers: logs each layer of this machine's terrain: how many pieces it keeps and the memory they take, how many it has built and how long those builds took on whichever threads built them, less the earlier layers' pieces they built or waited for, how many reads its cache served, how many waited for another thread building the same piece and for how long, how often the cache was emptied, and what's particular to its pieces, such as the cave cells' faces and reach. Also logs the terrain recipe's hash, which every machine should share."),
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
		TEXT("raf.World.Verify: builds every piece the layers of this machine's terrain keep again from scratch, and compares each with the kept one, then checks what kept pieces must agree on among themselves, such as the cave cells' shared vertices. A mismatch means a piece depends on more than its inputs, such as the thread or the order it was built in; a problem among pieces means a bug in how they're built, such as in the cell clipper. Either logs a warning."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&VerifyLayersCommand));
}

#endif // !UE_BUILD_SHIPPING
