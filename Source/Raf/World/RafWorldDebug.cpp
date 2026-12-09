// The world generator's debug views, and its development console commands, which don't exist in shipping builds.

#include "RafWorldDebug.h"
#include "RafBiomeField.h"
#include "RafBiomeLibrary.h"
#include "RafCaveGraph.h"
#include "RafCaveSites.h"
#include "RafGreyboxRoom.h"
#include "RafMegastructure.h"
#include "RafMegastructureInsert.h"
#include "RafMegastructureModule.h"
#include "RafModularMegastructure.h"
#include "RafPlayerController.h"
#include "RafSaveComponent.h"
#include "RafSaveSubsystem.h"
#include "RafToggleInteractableComponent.h"
#include "RafTerrainChunks.h"
#include "RafTerrainField.h"
#include "RafTerrainMesher.h"
#include "RafTerrainNoise.h"
#include "RafVoronoiCell.h"
#include "RafWorldGenerator.h"
#include "Raf.h"
#include "Async/ParallelFor.h"
#include "Components/CapsuleComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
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
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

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
		TEXT("Draws the exact cave graph within 600 m of the local player's view, through the rock. 1: where the caves look it up, before noise bends it into the tunnels. 2: bent back into the world, along the tunnels. Edges are orange through rock, yellow along hall walls, cyan inside halls, red where cut at Max Reach and dark grey where erased (Cave Edge Erase Chance), which carve nothing; junctions are magenta, and sites white, blue when hollow and grey when they gave way. The graph goes on above the ground, where it carves nothing. Found again each time the view moves 40 m."));

	TAutoConsoleVariable<bool> CVarDebugMegastructures(
		TEXT("raf.World.DebugMegastructures"),
		false,
		TEXT("Draws the pockets the megastructure plan carves for rooms within 4 km of the local player's view, through the rock: green where this machine has the room, magenta where it doesn't yet, and grey where a room gave way to a closer neighbour's and carves nothing. Lists how many there are and the nearest on screen. Found again each time the view moves 100 m."));

	TAutoConsoleVariable<bool> CVarDebugMegastructureGrid(
		TEXT("raf.World.DebugMegastructureGrid"),
		false,
		TEXT("Draws the megastructure modules this machine has on their grid, through walls: each cell as a box, and each socket as a circle on its face, green where it connects to a neighbour's and red where it doesn't, with a line toward a shaft's side and a yellow circle inside it where an insert stands on the face. Lists the counts on screen."));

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

	/** How far from the local player's view raf.World.DebugMegastructures draws the planned rooms */
	constexpr double MegastructureDebugRadius = 400000.0;

	/** How far the view moves before raf.World.DebugMegastructures finds the rooms again */
	constexpr double MegastructureDebugRefresh = 10000.0;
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
	if (RafWorldDebug::CVarDebugMegastructures.GetValueOnGameThread())
	{
		DrawMegastructures(Generator);
	}
	if (RafWorldDebug::CVarDebugMegastructureGrid.GetValueOnGameThread())
	{
		DrawMegastructureGrid(Generator);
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
				RafMachineTag(World), Generator.GetSeed(), ShownCount, FarCount, CollisionOnlyCount, EmptyCount, BuildingNow, Chunks.GetQueuedCount(), TriangleTotal,
				Stats.MeshedCount > 0 ? Stats.MeshedBuildSeconds * 1000.0 / Stats.MeshedCount : 0.0,
				Stats.BuiltCount > Stats.MeshedCount ? (Stats.TotalBuildSeconds - Stats.MeshedBuildSeconds) * 1000.0 / (Stats.BuiltCount - Stats.MeshedCount) : 0.0)
			: FString::Printf(TEXT("%s world generator: waiting for the seed"), RafMachineTag(World));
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

		// The cave graph is gathered once for the whole view, and each block of points takes its share, so a lookup weighs
		// only the edges near its block, as chunk builds do
		FRafTerrainField::FCaveGraphCells Graph;
		Field->GatherCaveGraph(Center - FVector(Reach * Step), Center + FVector(Reach * Step), Graph);
		constexpr int32 Block = 8;
		const int32 Blocks = FMath::DivideAndRoundUp(2 * Reach + 1, Block);
		TArray<FRafTerrainField::FCaveGraphCells> BlockGraphs;
		BlockGraphs.SetNum(Blocks * Blocks * Blocks);
		TBitArray<> KnownBlocks(false, BlockGraphs.Num());
		const auto GetGraph = [&](int32 OffsetX, int32 OffsetY, int32 OffsetZ) -> const FRafTerrainField::FCaveGraphCells&
		{
			const FIntVector Index((OffsetX + Reach) / Block, (OffsetY + Reach) / Block, (OffsetZ + Reach) / Block);
			const int32 BlockIndex = Index.X + Blocks * (Index.Y + Blocks * Index.Z);
			if (!KnownBlocks[BlockIndex])
			{
				const FVector First = Center + FVector(Index.X * Block - Reach, Index.Y * Block - Reach, Index.Z * Block - Reach) * Step;
				const FVector Last = Center + FVector(FMath::Min(Index.X * Block + Block - 1, 2 * Reach) - Reach, FMath::Min(Index.Y * Block + Block - 1, 2 * Reach) - Reach, FMath::Min(Index.Z * Block + Block - 1, 2 * Reach) - Reach) * Step;
				Field->FilterCaveGraph(Graph, First, Last, BlockGraphs[BlockIndex]);
				KnownBlocks[BlockIndex] = true;
			}
			return BlockGraphs[BlockIndex];
		};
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
					const double Distance = Field->GetCaveDistance(Point, Ground, GetGraph(OffsetX, OffsetY, OffsetZ));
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
				const FColor EdgeColor = Edge.bErased ? FColor(70, 70, 70) : Edge.CutEnds != 0 ? FColor::Red : (Edge.HollowCount == 0 ? FColor::Orange : (Edge.HollowCount == 3 ? FColor::Cyan : FColor::Yellow));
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
			? FString::Printf(TEXT("%s cave graph: the cave cells are too small to draw %.0f m of them"), RafMachineTag(World), GraphDebugRadius / 100.0)
			: FString::Printf(TEXT("%s cave graph %s: %d sites and %d edges within %.0f m"), RafMachineTag(World),
				Mode >= 2 ? TEXT("bent back into the world") : TEXT("where the caves look it up"), GraphSiteCount, GraphEdgeCount, GraphDebugRadius / 100.0));
	}
#endif
}

void FRafWorldDebugViews::DrawMegastructures(const ARafWorldGenerator& Generator)
{
#if ENABLE_DRAW_DEBUG
	using namespace RafWorldDebug;

	const UWorld* const World = Generator.GetWorld();
	const TSharedPtr<const FRafTerrainField> Field = Generator.GetTerrainField();
	const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	if (!Field.IsValid() || !PlayerController)
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// the plan keeps its regions, but the rooms near the view are found again only for a new field or once the view has moved on
	if (MegastructureField.Pin() != Field || FVector::Dist(ViewLocation, MegastructureCenter) > MegastructureDebugRefresh)
	{
		MegastructureField = Field;
		MegastructureCenter = ViewLocation;
		MegastructureBoxes.Reset();
		TArray<TSharedRef<const FRafMegastructures::FRegion>> Near;
		bMegastructuresRefused = !Field->GetCaves().GetMegastructures().GetRoomsNear(ViewLocation, MegastructureDebugRadius, Near, true);
		for (const TSharedRef<const FRafMegastructures::FRegion>& Region : Near)
		{
			FMegastructureBox& Box = MegastructureBoxes.AddDefaulted_GetRef();
			Box.Region = Region->Key;
			Box.Center = Region->Room.Center;
			Box.HalfSize = Region->Room.PocketHalfSize;
			Box.bGaveWay = Region->bGaveWay;
		}
	}

	// the rooms this machine has: spawned on the server, replicated on clients, each knowing its region
	TSet<FIntVector> Present;
	for (TActorIterator<ARafMegastructure> It(World); It; ++It)
	{
		Present.Add(It->GetRegion());
	}

	const FMegastructureBox* Nearest = nullptr;
	double NearestSquared = 0.0;
	int32 RoomCount = 0;
	int32 PresentCount = 0;
	for (const FMegastructureBox& Box : MegastructureBoxes)
	{
		const bool bPresent = Present.Contains(Box.Region);
		const FColor Color = Box.bGaveWay ? FColor(110, 110, 110) : (bPresent ? FColor::Green : FColor::Magenta);
		DrawDebugBox(World, Box.Center, Box.HalfSize, Color, false, -1.0f, SDPG_Foreground, 4.0f);
		if (Box.bGaveWay)
		{
			continue;
		}
		++RoomCount;
		PresentCount += bPresent ? 1 : 0;
		const double Squared = FVector::DistSquared(Box.Center, ViewLocation);
		if (!Nearest || Squared < NearestSquared)
		{
			Nearest = &Box;
			NearestSquared = Squared;
		}
	}

	if (GEngine)
	{
		FString Message;
		if (bMegastructuresRefused)
		{
			Message = FString::Printf(TEXT("%s megastructures: the regions are too small to draw %.0f km of them"), RafMachineTag(World), MegastructureDebugRadius / 100000.0);
		}
		else if (Nearest)
		{
			Message = FString::Printf(TEXT("%s megastructures: %d planned rooms within %.0f km, %d of them on this machine; the nearest is %.0f m away, in region (%d, %d, %d)%s"),
				RafMachineTag(World), RoomCount, MegastructureDebugRadius / 100000.0, PresentCount, FMath::Sqrt(NearestSquared) / 100.0,
				Nearest->Region.X, Nearest->Region.Y, Nearest->Region.Z, Present.Contains(Nearest->Region) ? TEXT("") : TEXT(", not spawned yet"));
		}
		else
		{
			Message = FString::Printf(TEXT("%s megastructures: no planned rooms within %.0f km"), RafMachineTag(World), MegastructureDebugRadius / 100000.0);
		}
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Generator.GetUniqueID()) + 2, 0.0f, FColor::Magenta, Message);
	}
#endif
}

void FRafWorldDebugViews::DrawMegastructureGrid(const ARafWorldGenerator& Generator) const
{
#if ENABLE_DRAW_DEBUG
	using namespace RafMegastructureGrid;

	const UWorld* const World = Generator.GetWorld();

	// The modules by the grid they stand on: their megastructure's, or their own for one placed in a level by hand.
	// Modules replicate their transforms, not their cells, so every machine reads each cell and turn back from them.
	struct FPlacedModule
	{
		const ARafMegastructureModule* Module = nullptr;
		FIntVector Cell = FIntVector::ZeroValue;
		int32 Turns = 0;
	};
	TMap<const AActor*, TArray<FPlacedModule>> Grids;
	for (TActorIterator<ARafMegastructureModule> It(World); It; ++It)
	{
		const AActor* const Megastructure = Cast<ARafModularMegastructure>(It->GetOwner());
		const AActor* const GridActor = Megastructure ? Megastructure : *It;
		const FTransform Relative = It->GetActorTransform().GetRelativeTransform(GridActor->GetActorTransform());
		const FVector Cells = Relative.GetLocation() / CellSize;
		FPlacedModule& Placed = Grids.FindOrAdd(GridActor).AddDefaulted_GetRef();
		Placed.Module = *It;
		Placed.Cell = FIntVector(FMath::RoundToInt32(Cells.X), FMath::RoundToInt32(Cells.Y), FMath::RoundToInt32(Cells.Z));
		Placed.Turns = FMath::RoundToInt32(Relative.Rotator().Yaw / 90.0) & 3;
	}

	// The inserts by their megastructure and the face they stand on, as their root's place on its grid in whole cm,
	// which is the face's center
	TMap<const AActor*, TMap<FIntVector, const ARafMegastructureInsert*>> InsertsByGrid;
	int32 InsertCount = 0;
	for (TActorIterator<ARafMegastructureInsert> It(World); It; ++It)
	{
		if (const AActor* const Megastructure = Cast<ARafModularMegastructure>(It->GetOwner()))
		{
			const FVector Relative = Megastructure->GetActorTransform().InverseTransformPosition(It->GetActorLocation());
			InsertsByGrid.FindOrAdd(Megastructure).Add(FIntVector(FMath::RoundToInt32(Relative.X), FMath::RoundToInt32(Relative.Y), FMath::RoundToInt32(Relative.Z)), *It);
			++InsertCount;
		}
	}

	const double HalfCell = CellSize * 0.5;
	int32 ModuleCount = 0;
	int32 SocketCount = 0;
	int32 ConnectedCount = 0;
	TArray<FRafMegastructureSocket> Sockets;
	for (const TPair<const AActor*, TArray<FPlacedModule>>& Grid : Grids)
	{
		const FTransform GridTransform = Grid.Key->GetActorTransform();
		const TMap<FIntVector, const ARafMegastructureInsert*>* const GridInserts = InsertsByGrid.Find(Grid.Key);

		// a cell reaches from under its floor, where its origin is, to the next floor up
		const auto GetCellCenter = [&](const FIntVector& Cell)
		{
			return FVector(Cell) * CellSize + FVector(0.0, 0.0, HalfCell - FloorHeight);
		};

		Sockets.Reset();
		for (const FPlacedModule& Placed : Grid.Value)
		{
			++ModuleCount;
			for (const FIntVector& Offset : Placed.Module->GetFootprint())
			{
				const FVector Center = GetCellCenter(Placed.Cell + TurnCell(Offset, Placed.Turns));
				DrawDebugBox(World, GridTransform.TransformPosition(Center), FVector(HalfCell), GridTransform.GetRotation(), FColor(90, 160, 255), false, -1.0f, SDPG_Foreground, 2.0f);
			}
			for (const FRafMegastructureSocket& Socket : Placed.Module->GetSockets())
			{
				Sockets.Add(PlaceSocket(Socket, Placed.Cell, Placed.Turns));
			}
		}

		for (const FRafMegastructureSocket& Socket : Sockets)
		{
			const FVector FaceCenter = GetFaceCenter(Socket.Cell, Socket.Face);
			const ARafMegastructureInsert* const* const FoundInsert = GridInserts ? GridInserts->Find(FIntVector(FMath::RoundToInt32(FaceCenter.X), FMath::RoundToInt32(FaceCenter.Y), FMath::RoundToInt32(FaceCenter.Z))) : nullptr;
			const ARafMegastructureInsert* const Insert = FoundInsert ? *FoundInsert : nullptr;
			const bool bConnected = Sockets.ContainsByPredicate([&](const FRafMegastructureSocket& Other) { return Connect(Socket, Other, Insert); });
			++SocketCount;
			ConnectedCount += bConnected ? 1 : 0;

			// a circle on the face, a little inside the cell so two that meet both show
			const FVector Normal(GetFaceOffset(Socket.Face));
			const FVector Center = GetCellCenter(Socket.Cell) + Normal * (HalfCell - 5.0);
			const FVector AxisA = IsWallFace(Socket.Face) ? FVector::UpVector : FVector::ForwardVector;
			const FVector AxisB = FVector::CrossProduct(Normal, AxisA);
			const FColor Color = bConnected ? FColor::Green : FColor::Red;
			const FVector WorldCenter = GridTransform.TransformPosition(Center);
			DrawDebugCircle(World, WorldCenter, 60.0, 24, Color, false, -1.0f, SDPG_Foreground, 3.0f,
				GridTransform.TransformVectorNoScale(AxisA), GridTransform.TransformVectorNoScale(AxisB), false);
			if (Insert)
			{
				DrawDebugCircle(World, WorldCenter, 40.0, 24, FColor::Yellow, false, -1.0f, SDPG_Foreground, 3.0f,
					GridTransform.TransformVectorNoScale(AxisA), GridTransform.TransformVectorNoScale(AxisB), false);
			}
			if (Socket.Type && Socket.Type->bHasSide)
			{
				DrawDebugLine(World, WorldCenter, GridTransform.TransformPosition(Center + FVector(GetFaceOffset(Socket.Side)) * 100.0), Color, false, -1.0f, SDPG_Foreground, 3.0f);
			}
		}
	}

	if (GEngine)
	{
		const FString Message = FString::Printf(TEXT("%s megastructure grid: %d modules, %d inserts, %d of %d sockets connected"), RafMachineTag(World), ModuleCount, InsertCount, ConnectedCount, SocketCount);
		GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Generator.GetUniqueID()) + 3, 0.0f, FColor::Green, Message);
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
			Ar.Logf(TEXT("%s raf.World.ChunkHash: this world has no world generator with a seed yet."), RafMachineTag(World));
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
				Ar.Logf(TEXT("%s raf.World.ChunkHash: no local pawn, so give a position: raf.World.ChunkHash <X> <Y> [<Z>] [far]"), RafMachineTag(World));
				return;
			}
			Location = Pawn->GetActorLocation();
		}

		// painted with the surfaces whatever raf.World.BiomeView shows, so the paint hash compares the same thing on every machine
		const ERafTerrainLod Lod = bFar ? ERafTerrainLod::Far : ERafTerrainLod::Near;
		const FRafTerrainGrid& Grid = Generator->GetGrid();
		const FIntVector Chunk = Grid.GetChunkAt(Location, Lod);
		const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = FRafTerrainChunks::BuildChunk(*Field, ERafBiomeView::Surfaces, Chunk, Grid.GetLayout(Lod));

		const FString PaintText = Field->GetBiomes().IsValid() ? FString::Printf(TEXT(", paint hash %08X"), ChunkMesh->PaintHash) : FString();
		// Into LogRaf through the output device alone: a console's device passes what it gets on to the log, and under
		// -ExecCmds the device is the log itself, so logging it separately as well would log it twice
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log,
			TEXT("%s raf.World.ChunkHash: seed %d, %schunk (%d, %d, %d) at X %.0f Y %.0f Z %.0f: %d vertices, %d triangles, hash %08X, shading hash %08X%s, built in %.1f ms"),
			RafMachineTag(World), Field->GetSeed(), bFar ? TEXT("far ") : TEXT(""), Chunk.X, Chunk.Y, Chunk.Z, Location.X, Location.Y, Location.Z,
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
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.HashArea: %s"), RafMachineTag(World), *Reason);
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
		FRafBiomeAssets BiomeAssets;
		const FRafWorldRecipe Recipe = FRafWorldRecipe(Seed, Generator->Terrain, Grid).WithBiomes(Generator->BiomeLibrary, BiomeAssets);
		const TSharedRef<const FRafTerrainField> Field = MakeShared<const FRafTerrainField>(Recipe);
		const TSharedPtr<const FRafTerrainField> WorldField = Generator->GetTerrainField();
		const bool bWorldSeed = WorldField.IsValid() && WorldField->GetSeed() == Seed;
		// the world's chunks were built from the recipe at play start, so they compare only while the settings are the same
		const bool bWorldTerrain = bWorldSeed && Generator->GetRecipe().GetHash() == Recipe.GetHash();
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

		// painted with the surfaces whatever raf.World.BiomeView shows, as raf.World.ChunkHash does, so the paint hashes compare the same thing
		const FRafTerrainChunkLayout Layouts[2] = { Grid.GetLayout(ERafTerrainLod::Near), Grid.GetLayout(ERafTerrainLod::Far) };
		const double StartTime = FPlatformTime::Seconds();
		ParallelFor(Chunks.Num(), [&Chunks, &Field, &Layouts](int32 Index)
		{
			FAreaChunk& Chunk = Chunks[Index];
			const TSharedRef<FRafTerrainChunkMesh> ChunkMesh = FRafTerrainChunks::BuildChunk(*Field, ERafBiomeView::Surfaces, Chunk.Key, Layouts[Chunk.Lod == ERafTerrainLod::Far ? 1 : 0]);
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
		// raf.World.BiomeView asks for, and its hash isn't kept.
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
		const bool bBiomes = Recipe.GetBiomes().IsValid();
		const FString BiomeText = bBiomes ? FString::Printf(TEXT("%s with biome hash %08X"), *Generator->BiomeLibrary->GetName(), Recipe.GetBiomeHash()) : FString(TEXT("none"));
		const FString Summary = FString::Printf(
			TEXT("seed %d, within %.0f m of X %.0f Y %.0f Z %.0f: %d near chunks, %d with terrain, and %d far, %d with terrain. Mesh hash %08X, shading hash %08X, paint hash %08X. Terrain recipe %08X, %g m chunks with %g m cells, flat shading %s, biomes %s, %s."),
			Seed, Radius / 100.0, Center.X, Center.Y, Center.Z, Counts[0], MeshedCounts[0], Counts[1], MeshedCounts[1], MeshHash, ShadingHash, bBiomes ? PaintHash : 0u,
			Recipe.GetHash(), Grid.ChunkSize / 100.0, Grid.CellSize / 100.0, Grid.bFlatShading ? TEXT("on") : TEXT("off"), *BiomeText, *Build);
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
			TEXT("%s raf.World.HashArea: %s %s%s%s Layers:%s%s"), RafMachineTag(World), *Summary, *Timing, *Comparison, *Rejected, *LayerText, *ListText);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice HashAreaCommand(
		TEXT("raf.World.HashArea"),
		TEXT("raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>] [chunk=<cm>]: builds every near and far terrain chunk within Radius cm (default 20000) of a point (default: your pawn, or your view without one; without Z, the ground at X Y) from scratch and logs one hash of all their meshes (positions and triangles), one of their shading (normals and UV0) and one of their paint, with build times. With chunk=, near chunks are that wide instead of the generator's Chunk Size, as in a level that sets it so. Every chunk's hashes go to a file under Saved/WorldHashes. The game waits while it builds. Equal hashes before and after a code change mean the change left the terrain's shape, shading and paint as they were; equal hashes on two machines given the same position mean they build the same terrain."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&HashArea));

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
	 *  Checks, on the world generator's settings and the baselines' seed, that a point's cave distance comes out the same
	 *  to the bit whichever box its cave graph was gathered for: the point's own, its block's share of a bigger gather
	 *  (as chunk builds take theirs), and the bigger gather itself. Logs a line and returns whether every point matched.
	 */
	bool TestCaveGathers(UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		if (!Generator)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.TestCaveCells: gathers: skipped, since this world has no world generator."), RafMachineTag(World));
			return true;
		}
		const FRafTerrainGrid Grid = Generator->GetGrid().ChunkSize > 0 ? Generator->GetGrid() : FRafTerrainGrid(Generator->ChunkSize, Generator->CellSize, Generator->bFlatShading);
		constexpr int32 TestSeed = 526522012;
		const FRafWorldRecipe Recipe(TestSeed, Generator->Terrain, Grid);
		const TSharedRef<const FRafTerrainField> Field = MakeShared<const FRafTerrainField>(Recipe);
		if (!Field->GetSettings().bCaves)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.TestCaveCells: gathers: skipped, since the generator's terrain has Caves off."), RafMachineTag(World));
			return true;
		}

		// three of the baselines' places, through tunnels and halls; each bigger gather is a 256 m box around one, and
		// each block 16 m wide, as a chunk's cave grid blocks are on its 2 m grid
		const FVector Places[] = { FVector(0.0, 0.0, -13500.0), FVector(-237000.0, -411000.0, -60000.0), FVector(523000.0, 187000.0, -13160.0) };
		constexpr double Half = 12800.0;
		constexpr double BlockSize = 1600.0;
		constexpr int32 PointsPerPlace = 400;
		int32 Checked = 0;
		int32 InCaves = 0;
		int32 Mismatched = 0;
		double Largest = 0.0;
		for (const FVector& Place : Places)
		{
			FRafTerrainField::FCaveGraphCells Whole;
			Field->GatherCaveGraph(Place - FVector(Half), Place + FVector(Half), Whole);
			for (int32 Index = 0; Index < PointsPerPlace; ++Index)
			{
				// spread at random, a block away from the bigger box's faces so every block lies inside it
				const uint64 Hash = RafTerrainNoise::HashPoint(0x6A7E5ull, Index, static_cast<int64>(Place.X), static_cast<int64>(Place.Y));
				const auto Unit = [Hash](int32 Shift) { return static_cast<double>((Hash >> Shift) & 0x1FFFFF) / 2097152.0; };
				const FVector Point = Place + FVector(2.0 * Unit(0) - 1.0, 2.0 * Unit(21) - 1.0, 2.0 * Unit(42) - 1.0) * (Half - BlockSize);
				const FVector BlockMin(FMath::FloorToDouble(Point.X / BlockSize) * BlockSize, FMath::FloorToDouble(Point.Y / BlockSize) * BlockSize, FMath::FloorToDouble(Point.Z / BlockSize) * BlockSize);

				FRafTerrainField::FCaveGraphCells Own;
				FRafTerrainField::FCaveGraphCells Filtered;
				Field->GatherCaveGraph(Point, Point, Own);
				Field->FilterCaveGraph(Whole, BlockMin, BlockMin + FVector(BlockSize), Filtered);
				const double Ground = Field->GetGroundHeight(Point.X, Point.Y);
				ERafCaveTerm OwnTerm = ERafCaveTerm::None;
				ERafCaveTerm FilteredTerm = ERafCaveTerm::None;
				ERafCaveTerm WholeTerm = ERafCaveTerm::None;
				const double OwnDistance = Field->GetCaveDistance(Point, Ground, Own, &OwnTerm);
				const double FilteredDistance = Field->GetCaveDistance(Point, Ground, Filtered, &FilteredTerm);
				const double WholeDistance = Field->GetCaveDistance(Point, Ground, Whole, &WholeTerm);
				++Checked;
				InCaves += OwnDistance < 0.0 ? 1 : 0;
				if (OwnDistance != FilteredDistance || OwnDistance != WholeDistance || OwnTerm != FilteredTerm || OwnTerm != WholeTerm)
				{
					++Mismatched;
					Largest = FMath::Max(Largest, FMath::Max(FMath::Abs(OwnDistance - FilteredDistance), FMath::Abs(OwnDistance - WholeDistance)));
				}
			}
		}

		const bool bPassed = Mismatched == 0;
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bPassed ? ELogVerbosity::Log : ELogVerbosity::Warning,
			TEXT("%s raf.World.TestCaveCells: gathers: %s. %d points around %d places, %d of them in the caves, each looked up through its own gather, its 16 m block's share of a 256 m gather, and the 256 m gather itself: %d came out differently, by up to %.4f m."),
			RafMachineTag(World), bPassed ? TEXT("passed") : TEXT("FAILED"), Checked, static_cast<int32>(UE_ARRAY_COUNT(Places)), InCaves, Mismatched, Largest / 100.0);
		return bPassed;
	}

	/** Farthest below a room's floor MeasureHallDrop looks for rock: about two of BP_WorldGenerator's cave cells, so a hall through two cells still shows */
	constexpr double MaxHallDrop = 60000.0;

	/** Step MeasureHallDrop takes down through the water */
	constexpr double HallDropStep = 100.0;

	/**
	 *  Returns how high a room hangs above its hall's floor: how far below Floor, the room's floor, the first rock lies
	 *  straight down, to the nearest HallDropStep. Negative when there's none within MaxHallDrop, and 0 when the caves
	 *  there couldn't be gathered.
	 */
	double MeasureHallDrop(const FRafTerrainField& Field, const FVector& Floor)
	{
		FRafTerrainField::FCaveGraphCells Column;
		Field.GatherCaveGraph(Floor - FVector(0.0, 0.0, MaxHallDrop), Floor, Column);
		if (!Column.bGathered)
		{
			return 0.0;
		}
		for (double Down = HallDropStep; Down <= MaxHallDrop; Down += HallDropStep)
		{
			const FVector Point = Floor - FVector(0.0, 0.0, Down);
			if (Field.GetCaveDistance(Point, Field.GetGroundHeight(Point.X, Point.Y), Column) > 0.0)
			{
				return Down;
			}
		}
		return -1.0;
	}

	/** Returns MeasureHallDrop's result as text for the log */
	FString DescribeHallDrop(double Drop)
	{
		if (Drop == 0.0)
		{
			return TEXT("an unknown height (the caves below couldn't be gathered)");
		}
		return Drop > 0.0 ? FString::Printf(TEXT("%.0f m"), Drop / 100.0) : FString::Printf(TEXT("more than %.0f m"), MaxHallDrop / 100.0);
	}

	/**
	 *  Checks the megastructures' halls on the world generator's settings, around the planned room nearest a place deep in
	 *  the caves: that the room's cell is solid through the cave sites' raw stages and hollow through all of them, their
	 *  tile and the cave cells, that points inside the room's pocket and up to 4 m around it are open water, and that each
	 *  point's cave distance comes out the same to the bit through its own gather, its 16 m block's share of a bigger
	 *  gather, and the bigger gather itself. It also logs how far the room hangs above its hall's floor. Returns whether it
	 *  passed.
	 */
	bool TestMegastructureHalls(UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		if (!Generator)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.TestCaveCells: megastructure halls: skipped, since this world has no world generator."), RafMachineTag(World));
			return true;
		}
		const FRafTerrainGrid Grid = Generator->GetGrid().ChunkSize > 0 ? Generator->GetGrid() : FRafTerrainGrid(Generator->ChunkSize, Generator->CellSize, Generator->bFlatShading);
		constexpr int32 TestSeed = 526522012;
		const FRafWorldRecipe Recipe(TestSeed, Generator->Terrain, Grid);
		const TSharedRef<const FRafTerrainField> Field = MakeShared<const FRafTerrainField>(Recipe);
		const FRafMegastructures& Plan = Field->GetCaves().GetMegastructures();
		if (!Plan.IsEnabled())
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.TestCaveCells: megastructure halls: skipped, since the generator's terrain has Caves or Megastructures off."), RafMachineTag(World));
			return true;
		}

		// the planned room nearest a place a kilometre under the seafloor
		const FVector Place(0.0, 0.0, -100000.0);
		constexpr double SearchRadius = 600000.0;
		TArray<TSharedRef<const FRafMegastructures::FRegion>> Near;
		Plan.GetRoomsNear(Place, SearchRadius, Near);
		const FRafMegastructures::FRegion* Region = nullptr;
		for (const TSharedRef<const FRafMegastructures::FRegion>& Candidate : Near)
		{
			if (!Region || FVector::DistSquared(Candidate->Room.GetFloor(), Place) < FVector::DistSquared(Region->Room.GetFloor(), Place))
			{
				Region = &Candidate.Get();
			}
		}
		if (!Region)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.TestCaveCells: megastructure halls: FAILED, since the plan has no room within %.0f km of (%.0f, %.0f, %.0f)."),
				RafMachineTag(World), SearchRadius / 100000.0, Place.X, Place.Y, Place.Z);
			return false;
		}
		const FRafMegastructures::FRoom& Room = Region->Room;
		FRafMegastructures::FPocket Pocket;
		Pocket.Center = Room.Center;
		Pocket.HalfSize = Room.PocketHalfSize;

		// the room's cell: solid before the Megastructure halls stage, hollow after it, however it's read
		const FRafCaveSites& Sites = Field->GetCaves().GetSites();
		const bool bRawSolid = !Sites.BuildRawSite(Room.Cell).bHollow;
		const bool bSiteHollow = Sites.BuildSite(Room.Cell).bHollow;
		TArray<FRafCaveSites::FSite> TileSites;
		Sites.GetSites(Room.Cell, FIntVector(1, 1, 1), TileSites);
		const bool bTileHollow = TileSites.Num() == 1 && TileSites[0].bHollow;
		const bool bCaveCellHollow = Field->GetCaves().GetCells().GetCell(Room.Cell)->bHollow;
		const bool bCellRight = bRawSolid && bSiteHollow && bTileHollow && bCaveCellHollow;

		// half the points well inside the pocket, half spread over it and 4 m around it, each block 16 m wide; the bigger
		// gather reaches a block beyond every block
		constexpr double BlockSize = 1600.0;
		constexpr double Around = 400.0;
		constexpr double WellInside = 50.0;
		constexpr int32 PointCount = 600;
		FRafTerrainField::FCaveGraphCells Whole;
		const FVector WholeReach = Room.PocketHalfSize + FVector(Around + 2.0 * BlockSize);
		Field->GatherCaveGraph(Room.Center - WholeReach, Room.Center + WholeReach, Whole);
		int32 Inside = 0;
		int32 InsideWrong = 0;
		int32 Outside = 0;
		int32 OutsideWrong = 0;
		int32 Mismatched = 0;
		double Largest = 0.0;
		for (int32 Index = 0; Index < PointCount; ++Index)
		{
			const uint64 Hash = RafTerrainNoise::HashPoint(0x90C4E7ull, Index, Region->Key.X, Region->Key.Y);
			const auto Unit = [Hash](int32 Shift) { return static_cast<double>((Hash >> Shift) & 0x1FFFFF) / 2097152.0; };
			const FVector Spread = (Index & 1) ? Room.PocketHalfSize + FVector(Around) : Room.PocketHalfSize - FVector(WellInside);
			const FVector Point = Room.Center + FVector(2.0 * Unit(0) - 1.0, 2.0 * Unit(21) - 1.0, 2.0 * Unit(42) - 1.0) * Spread;
			const FVector BlockMin(FMath::FloorToDouble(Point.X / BlockSize) * BlockSize, FMath::FloorToDouble(Point.Y / BlockSize) * BlockSize, FMath::FloorToDouble(Point.Z / BlockSize) * BlockSize);

			FRafTerrainField::FCaveGraphCells Own;
			FRafTerrainField::FCaveGraphCells Filtered;
			Field->GatherCaveGraph(Point, Point, Own);
			Field->FilterCaveGraph(Whole, BlockMin, BlockMin + FVector(BlockSize), Filtered);
			const double Ground = Field->GetGroundHeight(Point.X, Point.Y);
			ERafCaveTerm OwnTerm = ERafCaveTerm::None;
			ERafCaveTerm FilteredTerm = ERafCaveTerm::None;
			ERafCaveTerm WholeTerm = ERafCaveTerm::None;
			const double OwnDistance = Field->GetCaveDistance(Point, Ground, Own, &OwnTerm);
			const double FilteredDistance = Field->GetCaveDistance(Point, Ground, Filtered, &FilteredTerm);
			const double WholeDistance = Field->GetCaveDistance(Point, Ground, Whole, &WholeTerm);
			if (OwnDistance != FilteredDistance || OwnDistance != WholeDistance || OwnTerm != FilteredTerm || OwnTerm != WholeTerm)
			{
				++Mismatched;
				Largest = FMath::Max(Largest, FMath::Max(FMath::Abs(OwnDistance - FilteredDistance), FMath::Abs(OwnDistance - WholeDistance)));
			}

			// the room floats in its cell's hall, so in and around its pocket is open water
			const double PocketDistance = FRafMegastructures::GetPocketDistance(Point, Pocket);
			if (PocketDistance < -WellInside)
			{
				++Inside;
				InsideWrong += OwnDistance < 0.0 ? 0 : 1;
			}
			else if (PocketDistance > WellInside)
			{
				++Outside;
				OutsideWrong += OwnDistance < 0.0 ? 0 : 1;
			}
		}

		const FVector Floor = Room.GetFloor();
		const FString DropText = DescribeHallDrop(MeasureHallDrop(*Field, Floor));
		const FString CellText = bCellRight
			? FString::Printf(TEXT("its cell (%lld, %lld, %lld), solid through the cave sites' raw stages, is hollow through all of them"), Room.Cell.X, Room.Cell.Y, Room.Cell.Z)
			: FString::Printf(TEXT("its cell (%lld, %lld, %lld) came out %s through the cave sites' raw stages, and %s through all of them, %s in their tile and %s in the cave cells"),
				Room.Cell.X, Room.Cell.Y, Room.Cell.Z, bRawSolid ? TEXT("solid") : TEXT("hollow"), bSiteHollow ? TEXT("hollow") : TEXT("solid"),
				bTileHollow ? TEXT("hollow") : TEXT("solid"), bCaveCellHollow ? TEXT("hollow") : TEXT("solid"));

		const bool bPassed = bCellRight && Mismatched == 0 && InsideWrong == 0 && OutsideWrong == 0 && Inside > 0 && Outside > 0;
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bPassed ? ELogVerbosity::Log : ELogVerbosity::Warning,
			TEXT("%s raf.World.TestCaveCells: megastructure halls: %s. The room in region (%d, %d, %d), whose floor is at (%.0f, %.0f, %.0f), %.0f m under the ground: %s; of %d points inside its pocket, %d weren't open water; of %d points up to 4 m around it, %d weren't; its hall's floor lies %s below it; and of %d points, %d came out differently through their own gather, their 16 m block's share of a bigger gather, and the bigger gather itself, by up to %.4f m."),
			RafMachineTag(World), bPassed ? TEXT("passed") : TEXT("FAILED"), Region->Key.X, Region->Key.Y, Region->Key.Z, Floor.X, Floor.Y, Floor.Z, (Field->GetGroundHeight(Floor.X, Floor.Y) - Floor.Z) / 100.0,
			*CellText, Inside, InsideWrong, Outside, OutsideWrong, *DropText, PointCount, Mismatched, Largest / 100.0);
		return bPassed;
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
				RafMachineTag(World), Case.Name, bPassed ? TEXT("passed") : TEXT("FAILED"), Cells.Num(), Sites.Num(), TieCount, OrderCount, OpenCount, EulerCount, VolumeCount, SphereCount, ErrorCount, SharedCount, DisagreeCount);
		}
		bAllPassed = TestCaveGathers(World, Ar) && bAllPassed;
		bAllPassed = TestMegastructureHalls(World, Ar) && bAllPassed;
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bAllPassed ? ELogVerbosity::Log : ELogVerbosity::Warning, TEXT("%s raf.World.TestCaveCells: %s"), RafMachineTag(World),
			bAllPassed ? TEXT("every case passed.") : TEXT("a case FAILED; see above."));
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice TestCaveCellsCommand(
		TEXT("raf.World.TestCaveCells"),
		TEXT("raf.World.TestCaveCells: checks the exact cell clipper the cave cells come from on lattices where every vertex is a tie, on coarse jitter where ties come by chance, and on jittered sites like the caves': that each cell comes out the same in three insertion orders, is closed, has no site inside a vertex's sphere and the right volume where that's known, and that cells sharing a vertex agree on it to the bit. Then, on the world generator's settings, that a point's cave distance comes out the same to the bit whichever box its cave graph was gathered or filtered for, and around the planned room nearest a place deep in the caves, that its cell is hollow and the water open in and around its pocket, again the same through every box, with how far the room hangs above its hall's floor. Logs one line per case."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&TestCaveCells));

	/** Logs what each layer of this machine's terrain has built and kept */
	void ListLayers(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		if (!Field.IsValid())
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Layers: this world has no world generator with a seed yet."), RafMachineTag(World));
			return;
		}

		FString Text = FString::Printf(TEXT("%s raf.World.Layers: seed %d, terrain recipe %08X."), RafMachineTag(World), Field->GetSeed(), Generator->GetRecipe().GetHash());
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
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Verify: this world has no world generator with a seed yet."), RafMachineTag(World));
			return;
		}

		bool bAllMatch = true;
		const FString Text = VerifyLayers(*Field, bAllMatch);
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), bAllMatch ? ELogVerbosity::Log : ELogVerbosity::Warning, TEXT("%s raf.World.Verify:%s"), RafMachineTag(World), *Text);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice VerifyCommand(
		TEXT("raf.World.Verify"),
		TEXT("raf.World.Verify: builds every piece the layers of this machine's terrain keep again from scratch, and compares each with the kept one, then checks what kept pieces must agree on among themselves, such as the cave cells' shared vertices. A mismatch means a piece depends on more than its inputs, such as the thread or the order it was built in; a problem among pieces means a bug in how they're built, such as in the cell clipper. Either logs a warning."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&VerifyLayersCommand));

	/** Radius raf.World.Megastructures looks in when none is given */
	constexpr double DefaultMegastructureListRadius = 500000.0;

	/** Most rooms raf.World.Megastructures lists, nearest first */
	constexpr int32 MaxMegastructuresListed = 20;

	/** Logs the rooms the megastructure plan puts near the local player, nearest first */
	void ListMegastructures(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		const APlayerController* const PlayerController = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		if (!Field.IsValid() || !PlayerController)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Megastructures: this world has no world generator with a seed yet, or no local player."), RafMachineTag(World));
			return;
		}
		const double Radius = Args.Num() > 0 ? FMath::Max(FCString::Atod(*Args[0]), 0.0) : DefaultMegastructureListRadius;

		// from the local player's pawn, or its view without one
		FVector Center;
		FRotator ViewRotation;
		PlayerController->GetPlayerViewPoint(Center, ViewRotation);
		if (const APawn* const Pawn = PlayerController->GetPawn())
		{
			Center = Pawn->GetActorLocation();
		}

		TArray<TSharedRef<const FRafMegastructures::FRegion>> Near;
		if (!Field->GetCaves().GetMegastructures().GetRoomsNear(Center, Radius, Near))
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.Megastructures: %.0f m takes in more than %lld regions. Give a smaller radius."),
				RafMachineTag(World), Radius / 100.0, FRafMegastructures::MaxRegionsAtOnce);
			return;
		}
		Near.Sort([&Center](const TSharedRef<const FRafMegastructures::FRegion>& A, const TSharedRef<const FRafMegastructures::FRegion>& B)
		{
			return FVector::DistSquared(A->Room.GetFloor(), Center) < FVector::DistSquared(B->Room.GetFloor(), Center);
		});

		TSet<FIntVector> Present;
		for (TActorIterator<ARafMegastructure> It(World); It; ++It)
		{
			Present.Add(It->GetRegion());
		}

		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.Megastructures: %d planned rooms within %.0f m of (%.0f, %.0f, %.0f)%s"),
			RafMachineTag(World), Near.Num(), Radius / 100.0, Center.X, Center.Y, Center.Z, Near.Num() > MaxMegastructuresListed ? *FString::Printf(TEXT(", the nearest %d below"), MaxMegastructuresListed) : TEXT(""));
		for (int32 Index = 0; Index < FMath::Min(Near.Num(), MaxMegastructuresListed); ++Index)
		{
			const FRafMegastructures::FRegion& Region = *Near[Index];
			const FVector Floor = Region.Room.GetFloor();
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.Megastructures:   region (%d, %d, %d): floor at (%.0f, %.0f, %.0f), %.0f m under the ground, %.0f m away, hanging %s above its hall's floor%s"),
				RafMachineTag(World), Region.Key.X, Region.Key.Y, Region.Key.Z, Floor.X, Floor.Y, Floor.Z, (Field->GetGroundHeight(Floor.X, Floor.Y) - Floor.Z) / 100.0,
				FVector::Dist(Floor, Center) / 100.0, *DescribeHallDrop(MeasureHallDrop(*Field, Floor)),
				Present.Contains(Region.Key) ? TEXT(", on this machine") : TEXT(", not spawned on this machine"));
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice MegastructuresCommand(
		TEXT("raf.World.Megastructures"),
		TEXT("raf.World.Megastructures [Radius]: logs the rooms the megastructure plan puts within Radius cm (default 500000) of the local player, nearest first: each one's region, where its floor is, how far under the ground and how far away, how high it hangs above its hall's floor, and whether this machine has the room. The server spawns rooms within Megastructure Spawn Radius of players, and clients get them through replication."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListMegastructures));

	/** Search radii raf.World.GoToMegastructure widens through until it finds a planned room; farther would read too many regions */
	constexpr double GoToSearchRadii[] = { 300000.0, 600000.0, 1200000.0 };

	/** Moves a player's character into the nearest planned room, spawning the room first */
	void GoToMegastructure(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const auto Refuse = [World, &Ar](const FString& Reason)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Warning, TEXT("%s raf.World.GoToMegastructure: %s"), RafMachineTag(World), *Reason);
		};
		if (!World || World->GetNetMode() == NM_Client)
		{
			Refuse(TEXT("it moves a player on the server, so it only runs on the host. Use it in the host's window, or with raf.Debug.ExecOn 0."));
			return;
		}

		// players in the order they joined; the host comes first
		const int32 PlayerIndex = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
		const AGameStateBase* const GameState = World->GetGameState();
		const APlayerState* const PlayerState = (GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)) ? GameState->PlayerArray[PlayerIndex].Get() : nullptr;
		ARafPlayerController* const PlayerController = PlayerState ? Cast<ARafPlayerController>(PlayerState->GetPlayerController()) : nullptr;
		if (!PlayerController)
		{
			Refuse(FString::Printf(TEXT("no player %d with a Raf player controller. Players are numbered in join order, 0 is the host."), PlayerIndex));
			return;
		}
		if (PlayerController->IsNoclipping())
		{
			Refuse(FString::Printf(TEXT("player %d is in noclip, without a character on the server. Run raf.Debug.Noclip %d to put them back first."), PlayerIndex, PlayerIndex));
			return;
		}
		ACharacter* const Character = Cast<ACharacter>(PlayerController->GetPawn());
		ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		const TSharedPtr<const FRafTerrainField> Field = Generator ? Generator->GetTerrainField() : nullptr;
		if (!Character || !Field.IsValid())
		{
			Refuse(FString::Printf(TEXT("player %d has no character, or this world has no world generator with a seed yet."), PlayerIndex));
			return;
		}

		// the nearest planned room, widening the search until one turns up
		const FVector From = Character->GetActorLocation();
		const FRafMegastructures& Plan = Field->GetCaves().GetMegastructures();
		TSharedPtr<const FRafMegastructures::FRegion> Nearest;
		TArray<TSharedRef<const FRafMegastructures::FRegion>> Near;
		double Searched = 0.0;
		for (const double Radius : GoToSearchRadii)
		{
			if (!Plan.GetRoomsNear(From, Radius, Near))
			{
				break;
			}
			Searched = Radius;
			for (const TSharedRef<const FRafMegastructures::FRegion>& Region : Near)
			{
				if (!Nearest.IsValid() || FVector::DistSquared(Region->Room.GetFloor(), From) < FVector::DistSquared(Nearest->Room.GetFloor(), From))
				{
					Nearest = Region;
				}
			}
			if (Nearest.IsValid())
			{
				break;
			}
		}
		ARafMegastructure* const Room = Nearest.IsValid() ? Generator->GetOrSpawnMegastructure(Nearest->Key) : nullptr;
		if (!Room)
		{
			Refuse(Nearest.IsValid()
				? FString::Printf(TEXT("the room in region (%d, %d, %d) couldn't be spawned; see the log."), Nearest->Key.X, Nearest->Key.Y, Nearest->Key.Z)
				: FString::Printf(TEXT("no planned room within %.0f km of player %d, the farthest the search could read."), Searched / 100000.0, PlayerIndex));
			return;
		}

		// stand on the room's floor, found by tracing down inside it from near its roof
		const FVector Floor = Nearest->Room.GetFloor();
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(RafGoToMegastructure), false, Character);
		const double Surface = World->LineTraceSingleByChannel(Hit, Floor + FVector(0.0, 0.0, 300.0), Floor - FVector(0.0, 0.0, 50.0), ECC_Visibility, Params) ? Hit.ImpactPoint.Z : Floor.Z + 50.0;
		const FVector Destination(Floor.X, Floor.Y, Surface + Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0);

		// facing the room's back wall, where the greybox room's door is
		const FRotator Facing(0.0, 90.0 * Nearest->Room.QuarterTurns + 180.0, 0.0);
		if (!Character->TeleportTo(Destination, Facing))
		{
			Refuse(FString::Printf(TEXT("player %d doesn't fit at (%.0f, %.0f, %.0f) in the room in region (%d, %d, %d)."), PlayerIndex, Destination.X, Destination.Y, Destination.Z, Nearest->Key.X, Nearest->Key.Y, Nearest->Key.Z));
			return;
		}
		PlayerController->SetControlRotation(Facing);
		PlayerController->ClientSetRotation(Facing, true);
		Ar.CategorizedLogf(LogRaf.GetCategoryName(), ELogVerbosity::Log, TEXT("%s raf.World.GoToMegastructure: moved player %d ('%s') into %s in region (%d, %d, %d), at (%.0f, %.0f, %.0f), %.0f m under the ground."),
			RafMachineTag(World), PlayerIndex, *PlayerState->GetPlayerName(), *Room->GetName(), Nearest->Key.X, Nearest->Key.Y, Nearest->Key.Z,
			Destination.X, Destination.Y, Destination.Z, (Field->GetGroundHeight(Floor.X, Floor.Y) - Floor.Z) / 100.0);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice GoToMegastructureCommand(
		TEXT("raf.World.GoToMegastructure"),
		TEXT("raf.World.GoToMegastructure [player index]: host only. Moves the player at that index in join order (0, the default, is the host) onto the floor of the nearest planned room, spawning the room first, facing its back wall, where the greybox room's door is. Rooms float in the middle of their halls; players can swim there, and this is the quick way. Refuses a player in noclip."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&GoToMegastructure));

	/** Spawns a megastructure of Class for raf.World.TestMegastructureState, outside the plan, at Location */
	ARafMegastructure* SpawnTestMegastructure(UWorld& World, UClass* Class, const FVector& Location)
	{
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World.SpawnActor<ARafMegastructure>(Class, Location, FRotator::ZeroRotator, Parameters);
	}

	/**
	 *  Checks that a megastructure's state comes back the way the world generator saves it: two megastructures of
	 *  Megastructure Class, one attached to the other, and a pawn attached to the outer one on a mount of its own, with
	 *  every toggle in both megastructures turned on and the pawn's Can Be Damaged turned off, written out
	 *  (ARafMegastructure::WriteState), destroyed, spawned again, attached again and read back (ReadState). Every toggle
	 *  must come back on, with its load hook run, which moves the greybox room's door, and the pawn's field must come
	 *  back. The attached megastructure and the pawn have a Raf Save of their own, as a container and a creature would,
	 *  so the state must take them in, the save must leave them to the outer one once that is registered as saved by
	 *  another, and each Raf Save's OnLoaded must be broadcast once. The state goes through a SaveGame archive in
	 *  between, as the world save writes it. Needs a game that has begun play. It all runs in the frame the
	 *  megastructures begin play, so their Raf Toggle Movers jump the doors into place; spread over frames, it would
	 *  read a door mid-slide.
	 */
	void TestMegastructureState(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const auto Report = [World, &Ar](bool bPassed, const FString& Text)
		{
			Ar.CategorizedLogf(LogRaf.GetCategoryName(), bPassed ? ELogVerbosity::Log : ELogVerbosity::Warning, TEXT("%s raf.World.TestMegastructureState: %s"), RafMachineTag(World), *Text);
		};
		if (!World || World->GetNetMode() == NM_Client)
		{
			Report(false, TEXT("it spawns megastructures, which only the server does, so it only runs on the host. Use it in the host's window, or with raf.Debug.ExecOn 0."));
			return;
		}
		if (!World->IsGameWorld() || !World->HasBegunPlay())
		{
			Report(false, TEXT("it needs a game that has begun play, since load hooks run only there. Run it in PIE, with raf.Debug.ExecOn 0."));
			return;
		}
		const ARafWorldGenerator* const Generator = ARafWorldGenerator::Find(World);
		UClass* const Class = (Generator && Generator->MegastructureClass) ? Generator->MegastructureClass.Get() : ARafGreyboxRoom::StaticClass();

		// far above the seafloor, where nothing else is; outside the plan, so they report nothing to the generator
		const FVector Place(0.0, 0.0, 5000000.0);

		// What a megastructure's state covers: the megastructure, one attached to it that also saves on its own, as a
		// container with an inventory would, and a pawn no player controls, with a Raf Save of its own, as a creature might
		struct FTestSet
		{
			ARafMegastructure* Outer = nullptr;
			ARafMegastructure* Inner = nullptr;
			APawn* Pawn = nullptr;
		};
		const auto SpawnSet = [World, Class, &Place]()
		{
			FTestSet Set;
			Set.Outer = SpawnTestMegastructure(*World, Class, Place);
			Set.Inner = SpawnTestMegastructure(*World, Class, Place + FVector(0.0, 0.0, 2000.0));
			if (!Set.Outer || !Set.Inner)
			{
				return Set;
			}
			Set.Inner->AttachToActor(Set.Outer, FAttachmentTransformRules::KeepWorldTransform);
			if (!Set.Inner->FindComponentByClass<URafSaveComponent>())
			{
				NewObject<URafSaveComponent>(Set.Inner, TEXT("Save"))->RegisterComponent();
			}

			// on a mount of the outer one's own, as a megastructure's class would make it, so the pawn has a key of its own
			USceneComponent* const Mount = NewObject<USceneComponent>(Set.Outer, TEXT("TestPawnMount"));
			Mount->RegisterComponent();
			Mount->AttachToComponent(Set.Outer->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Set.Pawn = World->SpawnActor<APawn>(APawn::StaticClass(), Place, FRotator::ZeroRotator, Parameters);
			if (Set.Pawn)
			{
				// a plain pawn has no root, which attaching needs
				USceneComponent* const PawnRoot = NewObject<USceneComponent>(Set.Pawn, TEXT("Root"));
				Set.Pawn->SetRootComponent(PawnRoot);
				PawnRoot->RegisterComponent();
				Set.Pawn->AttachToComponent(Mount, FAttachmentTransformRules::KeepRelativeTransform);
				NewObject<URafSaveComponent>(Set.Pawn, TEXT("Save"))->RegisterComponent();
			}
			return Set;
		};
		const auto GetToggles = [](const FTestSet& Set)
		{
			TArray<URafToggleInteractableComponent*> Toggles;
			for (ARafMegastructure* const Megastructure : { Set.Outer, Set.Inner })
			{
				TInlineComponentArray<URafToggleInteractableComponent*> Found(Megastructure);
				Toggles.Append(Found);
			}
			return Toggles;
		};
		const auto DestroySet = [](const FTestSet& Set)
		{
			for (AActor* const Actor : TArray<AActor*, TInlineAllocator<3>>{ Set.Pawn, Set.Inner, Set.Outer })
			{
				if (IsValid(Actor))
				{
					Actor->Destroy();
				}
			}
		};
		// a Raf Save's OnLoaded toggles a probe, so a broadcast shows; a second one would toggle it back, and show as none
		const auto AddLoadedProbe = [](AActor& Actor) -> USceneComponent*
		{
			URafSaveComponent* const Save = Actor.FindComponentByClass<URafSaveComponent>();
			if (!Save)
			{
				return nullptr;
			}
			USceneComponent* const Probe = NewObject<USceneComponent>(&Actor, TEXT("LoadedProbe"));
			Probe->RegisterComponent();
			Save->OnLoaded.AddDynamic(Probe, &UActorComponent::ToggleActive);
			return Probe;
		};

		const FTestSet First = SpawnSet();
		const TArray<URafToggleInteractableComponent*> Before = (First.Outer && First.Inner) ? GetToggles(First) : TArray<URafToggleInteractableComponent*>();
		if (Before.IsEmpty())
		{
			DestroySet(First);
			Report(true, FString::Printf(TEXT("skipped, since %s couldn't be spawned or has no toggle to test with."), *GetNameSafe(Class)));
			return;
		}
		if (!First.Pawn)
		{
			DestroySet(First);
			Report(false, TEXT("FAILED: the test pawn couldn't be spawned."));
			return;
		}

		// turn every toggle on, and remember where what each one is attached to (the greybox room's door) went
		TArray<FVector> OnPlaces;
		for (URafToggleInteractableComponent* const Toggle : Before)
		{
			Toggle->SetIsOn(true);
			OnPlaces.Add(Toggle->GetAttachParent() ? Toggle->GetAttachParent()->GetRelativeLocation() : FVector::ZeroVector);
		}
		// one of the pawn's own SaveGame fields, which starts on
		First.Pawn->SetCanBeDamaged(false);
		FRafMegastructureState Written;
		First.Outer->WriteState(Written);

		// registered as saved by another, as a planned megastructure is, the outer one takes the others' records away
		bool bLeftToOuter = false;
		if (URafSaveSubsystem* const SaveSubsystem = URafSaveSubsystem::Get(World))
		{
			SaveSubsystem->RegisterSavedByOther(*First.Outer);
			bLeftToOuter = SaveSubsystem->IsSavedByOther(*First.Inner) && SaveSubsystem->IsSavedByOther(*First.Pawn);
			SaveSubsystem->UnregisterSavedByOther(*First.Outer);
			bLeftToOuter = bLeftToOuter && !SaveSubsystem->IsSavedByOther(*First.Inner) && !SaveSubsystem->IsSavedByOther(*First.Pawn);
		}
		DestroySet(First);

		// through a SaveGame archive, as the world save writes the generator's fields, so a member missing its SaveGame
		// flag comes back empty here as it would from a file
		TArray<uint8> Bytes;
		{
			FMemoryWriter Writer(Bytes, true);
			FObjectAndNameAsStringProxyArchive Archive(Writer, false);
			Archive.ArIsSaveGame = true;
			Archive.ArNoDelta = true;
			FRafMegastructureState::StaticStruct()->SerializeItem(Archive, &Written, nullptr);
		}
		FRafMegastructureState State;
		{
			FMemoryReader Reader(Bytes, true);
			FObjectAndNameAsStringProxyArchive Archive(Reader, true);
			Archive.ArIsSaveGame = true;
			Archive.ArNoDelta = true;
			FRafMegastructureState::StaticStruct()->SerializeItem(Archive, &State, nullptr);
		}
		TArray<FString> Keys;
		for (const FRafSavedObject& Object : State.Objects)
		{
			Keys.Add(Object.Key);
		}

		// fresh ones start as their classes set them; the state must turn the toggles on and run their hooks, give the pawn
		// its field back, and have the Raf Saves of the two attached actors broadcast OnLoaded
		const FTestSet Second = SpawnSet();
		const TArray<URafToggleInteractableComponent*> After = (Second.Outer && Second.Inner) ? GetToggles(Second) : TArray<URafToggleInteractableComponent*>();
		if (After.Num() != Before.Num() || !Second.Pawn)
		{
			DestroySet(Second);
			Report(false, FString::Printf(TEXT("FAILED: the second set has %d toggles in %s, the first had %d%s."), After.Num(), *GetNameSafe(Class), Before.Num(),
				Second.Pawn ? TEXT("") : TEXT(", and its pawn couldn't be spawned")));
			return;
		}
		USceneComponent* const InnerProbe = AddLoadedProbe(*Second.Inner);
		USceneComponent* const PawnProbe = AddLoadedProbe(*Second.Pawn);
		const bool bInnerProbeWasActive = InnerProbe && InnerProbe->IsActive();
		const bool bPawnProbeWasActive = PawnProbe && PawnProbe->IsActive();
		Second.Outer->ReadState(State);
		int32 NotOn = 0;
		int32 NotMoved = 0;
		for (int32 Index = 0; Index < After.Num(); ++Index)
		{
			NotOn += After[Index]->IsOn() ? 0 : 1;
			const FVector Place2 = After[Index]->GetAttachParent() ? After[Index]->GetAttachParent()->GetRelativeLocation() : FVector::ZeroVector;
			NotMoved += Place2.Equals(OnPlaces[Index], 0.01) ? 0 : 1;
		}
		const bool bPawnRestored = !Second.Pawn->CanBeDamaged();
		const bool bInnerLoaded = InnerProbe && InnerProbe->IsActive() != bInnerProbeWasActive;
		const bool bPawnLoaded = PawnProbe && PawnProbe->IsActive() != bPawnProbeWasActive;
		DestroySet(Second);

		const bool bPassed = NotOn == 0 && NotMoved == 0 && bLeftToOuter && bPawnRestored && bInnerLoaded && bPawnLoaded
			&& State.Objects.Num() == Written.Objects.Num() && State.Objects.Num() > 0;
		Report(bPassed, FString::Printf(TEXT("%s. Two %s, one attached to the other, and a pawn attached on a mount of its own, those two with a Raf Save of their own, saved %d objects (%s) and %d bytes of the outer one's own fields, %d bytes through a SaveGame archive, and %d objects came back from it. After spawning them again and reading that back, %d of %d toggles weren't on, %d of what they're attached to weren't where turning them on puts it, the pawn's Can Be Damaged %s, and On Loaded %s for the attached one's Raf Save and %s for the pawn's. The save %s the attached ones to the outer once that was registered as saved by another."),
			bPassed ? TEXT("passed") : TEXT("FAILED"), *GetNameSafe(Class), Written.Objects.Num(), *FString::Join(Keys, TEXT(", ")), Written.Fields.Num(), Bytes.Num(), State.Objects.Num(), NotOn, After.Num(), NotMoved,
			bPawnRestored ? TEXT("came back off") : TEXT("did NOT come back off"),
			bInnerLoaded ? TEXT("was broadcast once") : TEXT("was NOT broadcast once"),
			bPawnLoaded ? TEXT("once") : TEXT("NOT once"),
			bLeftToOuter ? TEXT("left") : TEXT("did NOT leave")));
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice TestMegastructureStateCommand(
		TEXT("raf.World.TestMegastructureState"),
		TEXT("raf.World.TestMegastructureState: host only. Checks that a megastructure's state comes back the way the world generator saves it: spawns two of Megastructure Class far above the seafloor, attaches one to the other and a plain pawn to the outer one, gives those two a Raf Save of their own, turns every toggle in both megastructures on and the pawn's Can Be Damaged off, writes their state, puts it through a SaveGame archive as the world save does, destroys them, spawns and attaches them again, reads the state back, and checks that every toggle is on again, its load hook moved what it's attached to (the greybox room's door), the pawn's field came back, and both Raf Saves broadcast On Loaded once. Then removes them. Needs a game that has begun play, such as PIE. They're outside the megastructure plan, so the generator neither saves nor counts them."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&TestMegastructureState));
}

#endif // !UE_BUILD_SHIPPING
