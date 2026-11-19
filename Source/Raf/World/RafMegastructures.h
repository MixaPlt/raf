#pragma once

#include "CoreMinimal.h"
#include "RafTerrainSettings.h"
#include "RafWorldLayer.h"
#include "Templates/Function.h"

class FRafCaveSites;
class FRafTerrainCaves;

/**
 *  The megastructure plan layer: where the megastructures stand, decided before the caves so that later stages of the
 *  caves can make room for them. The caves are divided into regions, each a whole number of cave cells (Megastructure
 *  Spacing), and a piece is one region's plan. Its stages, in order:
 *  - Place picks, with the chance Megastructure Chance, a cave cell inside the region for a room: a solid cell that
 *    keeps its point, with its point far enough from the cell's faces for the room's pocket, even where the bend
 *    stretches it, to clear the widest tunnels along the cell's edges, and deep enough under the ground for the pocket
 *    to hang clear of the ceiling of rock the halls keep. It tries up to MaxAttempts cells, each from its own hash, and
 *    the first that fits wins; with none, the region holds no room. The room stands at the cell's point as it lands in
 *    the world: the caves are looked up at bent positions, so the room's place is the point unbent.
 *  - Spacing marks a room that gave way: one closer than half a region to a neighbouring region's room that ranks
 *    higher. It reads the neighbours' Place, never their Spacing, so a region decides from its neighbours alone, and a
 *    room that gave way stays in the plan, marked, for the debug views.
 *  Place reads only the cave sites' raw stages (FRafCaveSites::BuildRawSite), the bend and the ground, never another
 *  layer's pieces, so the cave sites' last stage, Megastructure halls, can read this plan: it hollows each room's cell,
 *  which keeps its point, so the room floats at its place in an open hall (IsRoomCell).
 *
 *  FRafTerrainCaves holds one and carves each room's pocket into the cave distance (GatherPockets), which keeps rock
 *  off the room wherever it would come near. The world generator spawns the rooms themselves near players and
 *  vehicles, on the server. Safe to use from any thread.
 */
class FRafMegastructures final : public IRafWorldLayer
{
public:

	/** Memory the kept regions may take before the cache is emptied, at about 200 bytes a region */
	static constexpr int64 MaxBytes = 4 * 1024 * 1024;

	/** Cells Place tries in a region before the region goes without a room */
	static constexpr int32 MaxAttempts = 8;

	/** Most regions one call of GetRoomsNear or GatherPockets reads */
	static constexpr int64 MaxRegionsAtOnce = 4096;

	/** A room: where it stands and the pocket of rock carved around it */
	struct FRoom
	{
		/** The lattice cell whose point the room stands at, which is also that cave site's ID */
		FInt64Vector Cell = FInt64Vector(0, 0, 0);

		/** The cell's point, in the bent space the caves are looked up in */
		FVector Point = FVector::ZeroVector;

		/** The pocket's center: the place in the world that the bend moves onto the cell's point */
		FVector Center = FVector::ZeroVector;

		/** Half the pocket's size along world X, Y and Z: Megastructure Pocket Size, turned with the room */
		FVector PocketHalfSize = FVector::ZeroVector;

		/** The room's yaw in quarter turns, 0 to 3, which keep the pocket aligned with the world's axes */
		int32 QuarterTurns = 0;

		/** Rank against neighbouring regions' rooms in Spacing: the higher keeps its room */
		uint64 Priority = 0;

		/** Returns where the room stands: the middle of the pocket's floor */
		FVector GetFloor() const { return Center - FVector(0.0, 0.0, PocketHalfSize.Z); }

		/** Returns the room's transform: on the middle of the pocket's floor, turned by its quarter turns */
		FTransform GetTransform() const;
	};

	/** One region's plan */
	struct FRegion
	{
		/** The region's coordinates: its first cave cell's, divided by the cells it spans along each axis */
		FIntVector Key = FIntVector::ZeroValue;

		/** Whether Place found a cell for a room */
		bool bPlaced = false;

		/** Whether that room gave way to a neighbouring region's closer room that ranks higher (Spacing) */
		bool bGaveWay = false;

		/** The room Place found; meaningful only when bPlaced */
		FRoom Room;

		/** Hash of everything above, for checking that the region comes out the same each time it's built */
		uint32 Hash = 0;

		/** Returns whether the region holds a room: one was placed and didn't give way */
		bool HasRoom() const { return bPlaced && !bGaveWay; }

		/** Returns the memory the region takes, for the cache's limit */
		int64 GetAllocatedBytes() const { return sizeof(FRegion); }
	};

	/** A room's pocket: a box aligned with the world's axes, in the world, not bent */
	struct FPocket
	{
		FVector Center = FVector::ZeroVector;
		FVector HalfSize = FVector::ZeroVector;
	};

	/**
	 *  Sets up the plan of InSettings, already corrected by the recipe, from InSeed. It reads InSites' raw stages,
	 *  InCaves' bend and the ground from InGroundHeight, all of which must outlive it, and only when a region is built,
	 *  so they needn't be ready yet.
	 */
	FRafMegastructures(const FRafTerrainSettings& InSettings, const FRafCaveSites& InSites, const FRafTerrainCaves& InCaves, TFunction<double(double, double)> InGroundHeight, uint64 InSeed);

	/**
	 *  Returns whether any region can hold a room: with Caves and Megastructures on, and cave cells big enough to leave
	 *  the room's clearance between a cell's point and the cell's faces (logged once when they aren't)
	 */
	bool IsEnabled() const { return bEnabled; }

	/** Returns how many cave cells a region spans along each axis */
	const FIntVector& GetRegionCells() const { return RegionCells; }

	/** Returns how close two rooms may come before one gives way: half a region's shortest side */
	double GetMinRoomDistance() const { return MinRoomDistance; }

	/** Returns the plan of the region at Key, building it first if no thread has */
	TSharedRef<const FRegion> GetRegion(const FIntVector& Key) const;

	/**
	 *  Returns whether the lattice cell at Cell holds a room that didn't give way, for the cave sites' Megastructure halls
	 *  stage. A room's cell lies inside its region, so this reads only Cell's region, building it first if no thread has.
	 */
	bool IsRoomCell(const FInt64Vector& Cell) const;

	/**
	 *  Sets OutRegions to the regions whose room's floor lies within Radius of Position, rooms that gave way included
	 *  when bWithGivenWay. Returns false, leaving it empty, when that would read more than MaxRegionsAtOnce regions.
	 */
	bool GetRoomsNear(const FVector& Position, double Radius, TArray<TSharedRef<const FRegion>>& OutRegions, bool bWithGivenWay = false) const;

	/**
	 *  Adds to OutPockets the pocket of every room that meets Box, in the world. Returns false, adding none, when that
	 *  would read more than MaxRegionsAtOnce regions.
	 */
	bool GatherPockets(const FBox& Box, TArray<FPocket>& OutPockets) const;

	/** Returns how far Position is from Pocket's walls: negative inside it, positive outside, in the world */
	static double GetPocketDistance(const FVector& Position, const FPocket& Pocket);

	//~ Begin IRafWorldLayer
	virtual const TCHAR* GetName() const override { return TEXT("Megastructures"); }
	virtual FRafLayerStats GetStats() const override { return Regions.GetStats(); }
	virtual int32 Verify(TArray<FString>& OutMismatches) const override;
	virtual FString GetDetails() const override;
	//~ End IRafWorldLayer

private:

	/** Builds the region at Key from scratch: Place, then Spacing against its neighbours' Place */
	TSharedRef<const FRegion> BuildRegion(const FIntVector& Key) const;

	/** Runs Place for the region at Key: sets OutRoom and returns true when a cell fits a room */
	bool PlaceRoom(const FIntVector& Key, FRoom& OutRoom) const;

	/**
	 *  Sets OutFirst and OutLast to the first and last regions, along each axis, that can hold a room whose pocket meets
	 *  Box. Returns false for more than MaxRegionsAtOnce regions.
	 */
	bool GetRegionRange(const FBox& Box, FIntVector& OutFirst, FIntVector& OutLast) const;

	/** Returns the hash of Region, field by field */
	static uint32 HashRegion(const FRegion& Region);

	/** Returns whether A and B hold the same plan, to the bit */
	static bool IsSame(const FRegion& A, const FRegion& B);

	/** The cell points, through their raw stages */
	const FRafCaveSites& Sites;

	/** The caves, for their bend */
	const FRafTerrainCaves& Caves;

	/** The ground's height at an X and Y, from the terrain field */
	TFunction<double(double, double)> GroundHeight;

	/** Whether rooms can be placed at all: Caves and Megastructures on */
	bool bEnabled = false;

	/** Megastructure Chance */
	double Chance = 0.0;

	/** Half of Megastructure Pocket Size, before a room's turn */
	FVector PocketHalfSize = FVector::ZeroVector;

	/** Cave cells a region spans along each axis */
	FIntVector RegionCells = FIntVector(1, 1, 1);

	/** Width and height of the cave cells */
	double CellSize = 0.0;
	double CellHeight = 0.0;

	/** How close two rooms may come before one gives way */
	double MinRoomDistance = 0.0;

	/**
	 *  Room a cell's point needs to its cell's nearest face before a room can stand there: the pocket, stretched by the
	 *  bend, clear of the widest tunnels and mouths along the cell's edges, with a margin. Once the cell is hollowed, that
	 *  keeps the room well clear of its hall's walls too, which stand out from the faces less than a tunnel's walls do.
	 */
	double RoomClearance = 0.0;

	/**
	 *  Least depth of a pocket's top under the ground: below the halls' roof of rock (Cave Hollow Cell Roof, and never
	 *  less than Cave Min Depth), with room for the roof's ridges and a margin, so a room hangs clear of its hall's ceiling
	 */
	double Roof = 0.0;

	/** Seeds of the chance, the cells tried, the turn and the priority, derived from the field's base seed */
	uint64 ChanceSeed = 0;
	uint64 CellSeed = 0;
	uint64 TurnSeed = 0;
	uint64 PrioritySeed = 0;

	/** The regions built so far */
	TRafLayerCache<FIntVector, FRegion> Regions;
};
