#pragma once

#include "CoreMinimal.h"
#include "RafTerrainField.generated.h"

/**
 *  Tunables for the generated terrain: hills and mountains for the ground, and the cave worms carved through it.
 *  ARafWorldGenerator holds one. Every machine builds the terrain from these settings and the replicated seed,
 *  so they must be the same on every machine: set them in the generator's Blueprint or in the level, never
 *  per machine or during play.
 */
USTRUCT(BlueprintType)
struct FRafTerrainSettings
{
	GENERATED_BODY()

	/** Height of the ground before hills and mountains are added */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm"))
	float BaseHeight = 0.0f;

	/** How far the hills rise above and dip below the base height, at most. Most hills stay within about half of it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="0"))
	float HillHeight = 6000.0f;

	/** Width of the largest hills. Each further layer adds hills half as wide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float HillSize = 40000.0f;

	/** Number of hill layers. More layers add finer bumps and cost more to generate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="1", ClampMax="10"))
	int32 HillLayers = 5;

	/** Height of each hill layer relative to the one before. Higher values make rougher ground. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="0", ClampMax="1"))
	float HillRoughness = 0.45f;

	/** Height of the tallest mountain ridges above the hills */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="0"))
	float MountainHeight = 15000.0f;

	/** Width of a mountain range's largest ridges */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float MountainSize = 60000.0f;

	/** Width of the patches of mountains and of the plains between them */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(Units="cm", ClampMin="1000"))
	float MountainRegionSize = 250000.0f;

	/** Roughly how much of the land has mountains, from 0 (none) to 1 (everywhere) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ground", meta=(ClampMin="0", ClampMax="1"))
	float MountainCoverage = 0.35f;

	/** Width of the square regions that each start their own cave worms */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="2000"))
	float CaveRegionSize = 25600.0f;

	/** Average number of cave worms that start in each region. 0 turns caves off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="8"))
	float CavesPerRegion = 1.0f;

	/** Length of the shortest cave worm */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="500"))
	float CaveMinLength = 8000.0f;

	/** Length of the longest cave worm. Longer worms make every chunk check caves from farther away, so generation slows down. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="500"))
	float CaveMaxLength = 25000.0f;

	/** Tunnel radius of the narrowest cave worm */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="50"))
	float CaveMinRadius = 250.0f;

	/** Tunnel radius of the widest cave worm */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="50"))
	float CaveMaxRadius = 600.0f;

	/** How much a tunnel's radius swells and narrows along its length, as a share of its radius */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(ClampMin="0", ClampMax="0.9"))
	float CaveRadiusVariation = 0.25f;

	/** Shallowest depth below the ground at which a worm starts */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveMinDepth = 500.0f;

	/** Deepest depth below the ground at which a worm starts */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveMaxDepth = 4000.0f;

	/** Distance along a worm over which its direction changes noticeably. Smaller values make twistier tunnels. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="500"))
	float CaveTurnDistance = 5000.0f;

	/** Steepest angle a tunnel climbs or descends at */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="Degrees", ClampMin="0", ClampMax="80"))
	float CaveMaxSlope = 30.0f;

	/** Rounds the edges where tunnels open onto the ground and where they cross each other */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="0"))
	float CaveEdgeRounding = 200.0f;

	/** Length of the straight pieces a worm is built from. Shorter pieces follow its turns more smoothly and cost more to generate. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Caves", meta=(Units="cm", ClampMin="50"))
	float CaveSegmentLength = 200.0f;
};

/** One straight piece of a cave worm: a tunnel whose radius changes from Start to End */
struct FRafCaveSegment
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	double StartRadius = 0.0;
	double EndRadius = 0.0;

	/** Everywhere this segment can change the terrain: the segment grown by its radius and FRafTerrainField::GetCaveReach */
	FBox Bounds = FBox(ForceInit);
};

/**
 *  The terrain's shape as a density field: positive inside rock, negative in air, zero on the surface. The ground
 *  height comes from layered noise, and caves are Perlin worms carved out of the ground: each region of the world
 *  starts a few worms, and each worm is a chain of tunnel segments whose direction is steered by noise.
 *
 *  Immutable after construction and safe to use from any thread. Every value depends only on the settings, the
 *  seed and the position asked about, never on what was generated before or on thread timing, so every machine
 *  builds identical terrain. It uses its own seeded noise in double precision because FMath::PerlinNoise2D works
 *  in float, can't be seeded and repeats every 256 units, which an endless world would show.
 */
class FRafTerrainField
{
public:

	/** Builds the field for Seed. Settings that contradict each other, such as a minimum above a maximum, are corrected. */
	FRafTerrainField(const FRafTerrainSettings& InSettings, int32 InSeed);

	/** Returns the height of the ground at X, Y, ignoring caves */
	double GetGroundHeight(double X, double Y) const;

	/** Adds every cave segment whose Bounds overlap Box to OutSegments */
	void GatherCaveSegments(const FBox& Box, TArray<FRafCaveSegment>& OutSegments) const;

	/**
	 *  Returns the density at Position. GroundHeight must be GetGroundHeight at Position's X and Y, and Segments must
	 *  include every segment whose Bounds contain Position (extra segments are skipped).
	 */
	double GetDensity(const FVector& Position, double GroundHeight, TConstArrayView<FRafCaveSegment> Segments) const;

	/**
	 *  Distance beyond a tunnel's wall within which its segment is still considered. It covers the edge rounding plus
	 *  a band around the surface, so a segment that's skipped can't move the surface anywhere, and neighbouring chunks
	 *  agree along their shared faces.
	 */
	double GetCaveReach() const { return CaveReach; }

	/** Returns the seed the field was built with */
	int32 GetSeed() const { return Seed; }

	/** Returns the settings the field was built with, after corrections */
	const FRafTerrainSettings& GetSettings() const { return Settings; }

private:

	/** Adds the segments of every worm that starts in region RegionX, RegionY to OutSegments */
	void GenerateRegionWorms(int64 RegionX, int64 RegionY, TArray<FRafCaveSegment>& OutSegments) const;

	/** Settings after corrections */
	FRafTerrainSettings Settings;

	/** Seed the field was built with */
	int32 Seed = 0;

	/** Seeds of the separate noise layers, derived from Seed */
	uint64 HillSeed = 0;
	uint64 MountainSeed = 0;
	uint64 MountainMaskSeed = 0;
	uint64 CaveSeed = 0;

	/** See GetCaveReach */
	double CaveReach = 0.0;
};
