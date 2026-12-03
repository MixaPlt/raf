#pragma once

#include "CoreMinimal.h"

class FRafTerrainField;
class URafBiomeDefinition;
class URafBiomeLibrary;
class URafSurfaceDefinition;

/** What the terrain is painted with: its surfaces, or one of the debug views that raf.World.BiomeView picks */
enum class ERafBiomeView : uint8
{
	/** The surfaces in their own colors */
	Surfaces,
	/** Each surface in a debug color of its own */
	SurfaceIds,
	/** Each biome in a debug color of its own */
	Biomes,
	/** Each depth zone in a debug color of its own */
	Zones,
	/** The seafloor in one debug color and caves in another */
	Caves,

	Count
};

/** A surface, biome or zone, by index, and how much of a place it covers */
struct FRafBiomeWeight
{
	int32 Index = INDEX_NONE;
	float Weight = 0.0f;
};

/** Weights of the few surfaces, biomes or zones a place has, kept on the stack */
using FRafBiomeWeights = TArray<FRafBiomeWeight, TInlineAllocator<16>>;

/** What the biome field needs to know about a point of the seafloor or the water above it */
struct FRafBiomePoint
{
	/** World position */
	FVector Position = FVector::ZeroVector;

	/** Normal of the ground there, pointing into the water. Straight up for points in open water. */
	FVector3f Normal = FVector3f::UpVector;

	/** Height of the ground at Position's X and Y, ignoring caves */
	double GroundHeight = 0.0;

	/** How far the ground lies above the average ground around it: negative in hollows, positive on ridges */
	double GroundShape = 0.0;
};

/** The assets a compiled biome field refers to by index. Only the game thread uses them. */
struct FRafBiomeAssets
{
	TArray<URafSurfaceDefinition*> Surfaces;
	TArray<URafBiomeDefinition*> Biomes;
	TArray<FText> ZoneNames;
};

/**
 *  The biomes of one world, compiled from a URafBiomeLibrary and the world seed into plain data. Immutable and safe to
 *  use from any thread, like FRafTerrainField. Every value depends only on the library, the seed and the point asked
 *  about, so every machine paints the same terrain and answers gameplay's questions the same way.
 *
 *  A point's depth below sea level picks its depth zone (zone borders wobble and blend), its depth below the ground
 *  around it says whether it's in a cave, and the Temperature and Richness maps pick one of the zone's seafloor or
 *  cave biomes. The biomes' surface rules then say which surfaces cover the ground there.
 *
 *  The surface table is a small texture the terrain material reads: one column per surface, plus columns of debug
 *  colors for the views (see ERafBiomeView). Painted chunks name columns of it, not surfaces, so a debug view is only
 *  a repaint.
 */
class FRafBiomeField
{
public:

	/** Most surfaces, biomes or zones one painted triangle mixes */
	static constexpr int32 MaxPaintWeights = 4;

	/** Rows of the surface table. Row 0 holds each column's linear color and roughness; the others are kept for textures. */
	static constexpr int32 TableRows = 4;

	/** Column of the surface table shown where nothing covers the ground, such as in a depth zone without biomes */
	static constexpr int32 MissingColumn = 0;

	/** Compiles Library for Seed. OutAssets gets the surfaces, biomes and zone names in index order. Problems with the library are logged to LogRaf. */
	FRafBiomeField(const URafBiomeLibrary& Library, int32 InSeed, FRafBiomeAssets& OutAssets);

	/** Returns how far below sea level height Z is. Negative above the sea. */
	double GetDepth(double Z) const { return SeaLevel - Z; }

	/** Returns the height of the sea surface */
	double GetSeaLevel() const { return SeaLevel; }

	/** Returns the cells of size CellSize between a point and the ground it's compared with for its ground shape */
	int32 GetGroundShapeCells(int32 CellSize) const;

	/**
	 *  Fills OutPoint for Position on Terrain. The ground height and ground shape come from the corners of the
	 *  CellSize grid around Position (GetGroundCorners), as chunks are painted.
	 */
	void MakePoint(const FRafTerrainField& Terrain, int32 CellSize, const FVector& Position, const FVector3f& Normal, FRafBiomePoint& OutPoint) const;

	/**
	 *  Fills OutHeights and OutShapes with the ground heights and ground shapes of a block of the CellSize grid's
	 *  corners on Terrain: CountX by CountY of them, row by row, the first at corner FirstX, FirstY. RafTerrainPainter
	 *  and MakePoint both take their corners from it, so gameplay's queries agree with the paint.
	 */
	void GetGroundCorners(const FRafTerrainField& Terrain, int32 CellSize, int64 FirstX, int64 FirstY, int32 CountX, int32 CountY, TArrayView<double> OutHeights, TArrayView<double> OutShapes) const;

	/** Returns the ground shape at a grid corner from its ground height and that of the corners Ground Shape Radius away */
	static double GetGroundShape(double Center, double West, double East, double South, double North)
	{
		return Center - 0.25 * (West + East + South + North);
	}

	/** Blends four corner values at Tx, Ty, each from 0 to 1. Written so a corner gives back exactly its own value. */
	static double Bilinear(double V00, double V10, double V01, double V11, double Tx, double Ty)
	{
		const double Bottom = (1.0 - Tx) * V00 + Tx * V10;
		const double Top = (1.0 - Tx) * V01 + Tx * V11;
		return (1.0 - Ty) * Bottom + Ty * Top;
	}

	/** Returns the Temperature (X) and Richness (Y) maps' values at X, Y, from 0 to 1 */
	FVector2D GetMapValues(double X, double Y) const;

	/** Returns how far inside a cave Point is, from 0 (seafloor or open water) to 1 (well inside) */
	double GetCaveAmount(const FRafBiomePoint& Point) const;

	/** Sets OutWeights to the depth zones at Point, strongest first, summing to 1. Empty without zones. */
	void GetZoneWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const;

	/** Sets OutWeights to the biomes at Point, strongest first. They sum to less than 1 where a zone there has no biomes. */
	void GetBiomeWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const;

	/** Sets OutWeights to the surfaces at Point, strongest first. They sum to less than 1 where a biome there has no base surface or a zone no biomes. */
	void GetSurfaceWeights(const FRafBiomePoint& Point, FRafBiomeWeights& OutWeights) const;

	/**
	 *  Sets OutWeights to what View paints at Point, as surface table columns: at most MaxPaintWeights, strongest
	 *  first, summing to 1. Whatever nothing covers goes to MissingColumn.
	 */
	void GetPaintWeights(const FRafBiomePoint& Point, ERafBiomeView View, FRafBiomeWeights& OutWeights) const;

	/** Returns the surface table's width: its number of columns */
	int32 GetTableWidth() const { return TableWidth; }

	/** Returns the surface table, TableRows rows of GetTableWidth() pixels each, row 0 first */
	const TArray<FLinearColor>& GetTable() const { return Table; }

	/** Returns the surface table column that shows entry Index of View, such as a biome in the Biomes view */
	int32 GetColumn(ERafBiomeView View, int32 Index) const;

	/** Returns the color of a surface table column */
	FLinearColor GetColumnColor(int32 Column) const;

	/** Returns the number of surfaces */
	int32 GetNumSurfaces() const { return Surfaces.Num(); }

	/** Returns the number of biomes */
	int32 GetNumBiomes() const { return Biomes.Num(); }

	/** Returns the number of depth zones */
	int32 GetNumZones() const { return Zones.Num(); }

	/** Returns the display name of surface Index */
	const FString& GetSurfaceName(int32 Index) const { return Surfaces[Index].Name; }

	/** Returns the display name of biome Index */
	const FString& GetBiomeName(int32 Index) const { return Biomes[Index].Name; }

	/** Returns the display name of depth zone Index */
	const FString& GetZoneName(int32 Index) const { return Zones[Index].Name; }

	/** Returns the seed the field was compiled for */
	int32 GetSeed() const { return Seed; }

private:

	/** A surface rule, compiled */
	struct FRule
	{
		int32 Surface = INDEX_NONE;
		double Opacity = 1.0;
		bool bLimitSlope = false;
		double MinSlope = 0.0;
		double MaxSlope = 180.0;
		double SlopeBlend = 0.0;
		bool bLimitDepth = false;
		double MinDepth = 0.0;
		double MaxDepth = 0.0;
		double DepthBlend = 0.0;
		bool bLimitGroundShape = false;
		double MinGroundShape = 0.0;
		double MaxGroundShape = 0.0;
		double GroundShapeBlend = 0.0;
		bool bPatches = false;
		double PatchSize = 1000.0;
		double PatchThreshold = 0.0;
		double PatchSoftness = 0.1;
		uint64 PatchSeed = 0;
	};

	/** A surface, compiled */
	struct FSurface
	{
		FString Name;
		FLinearColor Color = FLinearColor::Gray;
		float Roughness = 0.8f;
	};

	/** A biome, compiled */
	struct FBiome
	{
		FString Name;
		/** Temperature and Richness */
		FVector2D MapPoint = FVector2D(0.5, 0.5);
		int32 BaseSurface = INDEX_NONE;
		TArray<FRule> Rules;
	};

	/** A depth zone, compiled */
	struct FZone
	{
		FString Name;
		double TopDepth = 0.0;
		double Wobble = 0.0;
		double Blend = 0.0;
		uint64 WobbleSeed = 0;
		TArray<int32> Biomes;
		TArray<int32> CaveBiomes;
	};

	/** Adds the biome among Candidates that the maps pick at MapValues, and the ones that blend with it, to OutWeights with Share of the weight */
	void AddMapBiomes(const TArray<int32>& Candidates, const FVector2D& MapValues, double Share, FRafBiomeWeights& OutWeights) const;

	/** Returns how much of the ground at Point a rule covers, from 0 to 1. Slope is in degrees and Depth below sea level. */
	double GetRuleCover(const FRule& Rule, const FRafBiomePoint& Point, double Slope, double Depth) const;

	/** Fills the surface table */
	void BuildTable();

	/** Returns the first surface table column of View's entries */
	int32 GetFirstColumn(ERafBiomeView View) const;

	int32 Seed = 0;

	double SeaLevel = 0.0;
	double BorderWobbleSize = 50000.0;
	double MapSize = 200000.0;
	double MapContrast = 1.0;
	/** Biome Border Width converted into a distance between map values */
	double MapBlend = 0.0;
	double CaveDepth = 0.0;
	double CaveBlend = 0.0;
	double GroundShapeRadius = 800.0;

	/** Seeds of the noise layers, derived from Seed */
	uint64 TemperatureSeed = 0;
	uint64 RichnessSeed = 0;

	TArray<FSurface> Surfaces;
	TArray<FBiome> Biomes;
	TArray<FZone> Zones;

	/** First column of each view's entries in the surface table */
	int32 SurfaceColumns = 0;
	int32 SurfaceIdColumns = 0;
	int32 BiomeColumns = 0;
	int32 ZoneColumns = 0;
	int32 CaveColumns = 0;
	int32 TableWidth = 0;

	TArray<FLinearColor> Table;
};
