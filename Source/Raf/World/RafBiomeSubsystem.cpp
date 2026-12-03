#include "RafBiomeSubsystem.h"
#include "RafBiomeDefinition.h"
#include "RafSurfaceDefinition.h"
#include "RafTerrainField.h"
#include "RafWorldGenerator.h"
#include "Raf.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Stats/Stats.h"

namespace RafBiomes
{
#if !UE_BUILD_SHIPPING
	TAutoConsoleVariable<bool> CVarDebugBiomes(
		TEXT("raf.World.DebugBiomes"),
		false,
		TEXT("Shows the depth, depth zone, map values and biomes at the local player's view on screen, and the biomes and surfaces where the view meets the terrain."));

	TAutoConsoleVariable<int32> CVarView(
		TEXT("raf.World.BiomeView"),
		0,
		TEXT("Paints the terrain with a debug view: 0 the surfaces, 1 a color per surface, 2 per biome, 3 per depth zone, 4 caves (blue seafloor, orange caves). Magenta is ground no biome covers."));
#endif

	/** How far raf.World.DebugBiomes looks for terrain along the view */
	constexpr double DebugTraceLength = 20000.0;

	/** Returns "[host]" or "[client]", so the screen shows which PIE window reported */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}

	/** Formats weights as "Name 70%, Name 30%" */
	FString FormatWeights(const FRafBiomeWeights& Weights, TFunctionRef<FString(int32)> GetName)
	{
		if (Weights.IsEmpty())
		{
			return TEXT("none");
		}

		FString Result;
		for (const FRafBiomeWeight& Entry : Weights)
		{
			if (!Result.IsEmpty())
			{
				Result += TEXT(", ");
			}
			Result += FString::Printf(TEXT("%s %.0f%%"), *GetName(Entry.Index), Entry.Weight * 100.0f);
		}
		return Result;
	}
}

URafBiomeSubsystem* URafBiomeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* const World = (GEngine && WorldContext) ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	return World ? World->GetSubsystem<URafBiomeSubsystem>() : nullptr;
}

ERafBiomeView URafBiomeSubsystem::GetRequestedView()
{
#if !UE_BUILD_SHIPPING
	const int32 Value = RafBiomes::CVarView.GetValueOnGameThread();
	if (Value > 0 && Value < static_cast<int32>(ERafBiomeView::Count))
	{
		return static_cast<ERafBiomeView>(Value);
	}
#endif
	return ERafBiomeView::Surfaces;
}

bool URafBiomeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void URafBiomeSubsystem::SetFields(TSharedPtr<const FRafTerrainField> InTerrain, TSharedPtr<const FRafBiomeField> InBiomes, const FRafBiomeAssets& InAssets, int32 InCellSize)
{
	Terrain = MoveTemp(InTerrain);
	Biomes = MoveTemp(InBiomes);
	CellSize = FMath::Max(InCellSize, 1);

	SurfaceAssets.Reset();
	for (URafSurfaceDefinition* const Surface : InAssets.Surfaces)
	{
		SurfaceAssets.Add(Surface);
	}
	BiomeAssets.Reset();
	for (URafBiomeDefinition* const Biome : InAssets.Biomes)
	{
		BiomeAssets.Add(Biome);
	}
	ZoneNames = InAssets.ZoneNames;
}

bool URafBiomeSubsystem::MakePoint(const FVector& Location, const FVector& Normal, FRafBiomePoint& OutPoint) const
{
	if (!Biomes.IsValid() || !Terrain.IsValid())
	{
		return false;
	}

	const FVector UnitNormal = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	Biomes->MakePoint(*Terrain, CellSize, Location, FVector3f(UnitNormal), OutPoint);
	return true;
}

bool URafBiomeSubsystem::HasBiomes() const
{
	return Biomes.IsValid() && Terrain.IsValid();
}

float URafBiomeSubsystem::GetDepth(const FVector& Location) const
{
	return Biomes.IsValid() ? static_cast<float>(Biomes->GetDepth(Location.Z)) : 0.0f;
}

URafBiomeDefinition* URafBiomeSubsystem::GetBiomeAt(const FVector& Location) const
{
	FRafBiomePoint Point;
	if (!MakePoint(Location, FVector::UpVector, Point))
	{
		return nullptr;
	}

	FRafBiomeWeights Weights;
	Biomes->GetBiomeWeights(Point, Weights);
	return (!Weights.IsEmpty() && BiomeAssets.IsValidIndex(Weights[0].Index)) ? BiomeAssets[Weights[0].Index].Get() : nullptr;
}

URafSurfaceDefinition* URafBiomeSubsystem::GetSurfaceAt(const FVector& Location, const FVector& Normal) const
{
	FRafBiomePoint Point;
	if (!MakePoint(Location, Normal, Point))
	{
		return nullptr;
	}

	FRafBiomeWeights Weights;
	Biomes->GetSurfaceWeights(Point, Weights);
	return (!Weights.IsEmpty() && SurfaceAssets.IsValidIndex(Weights[0].Index)) ? SurfaceAssets[Weights[0].Index].Get() : nullptr;
}

FText URafBiomeSubsystem::GetDepthZoneNameAt(const FVector& Location) const
{
	FRafBiomePoint Point;
	if (!MakePoint(Location, FVector::UpVector, Point))
	{
		return FText::GetEmpty();
	}

	FRafBiomeWeights Weights;
	Biomes->GetZoneWeights(Point, Weights);
	return (!Weights.IsEmpty() && ZoneNames.IsValidIndex(Weights[0].Index)) ? ZoneNames[Weights[0].Index] : FText::GetEmpty();
}

void URafBiomeSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if !UE_BUILD_SHIPPING
	if (RafBiomes::CVarDebugBiomes.GetValueOnGameThread())
	{
		DrawDebug();
	}
#endif
}

TStatId URafBiomeSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URafBiomeSubsystem, STATGROUP_Tickables);
}

void URafBiomeSubsystem::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* const World = GetWorld();
	if (!World || !GEngine)
	{
		return;
	}

	const uint64 KeyBase = static_cast<uint64>(GetUniqueID()) << 8;
	int32 MessageCount = 0;
	const auto Show = [&](const FColor& Color, const FString& Text)
	{
		GEngine->AddOnScreenDebugMessage(KeyBase + MessageCount++, 0.0f, Color, Text);
	};
	const TCHAR* const Tag = RafBiomes::MachineTag(World);

	if (!HasBiomes())
	{
		Show(FColor::Cyan, FString::Printf(TEXT("%s biomes: %s"), Tag,
			Terrain.IsValid() ? TEXT("the world generator has no Biome Library") : TEXT("no world generator with a seed yet")));
		return;
	}

	const auto ZoneName = [this](int32 Index) { return Biomes->GetZoneName(Index); };
	const auto BiomeName = [this](int32 Index) { return Biomes->GetBiomeName(Index); };
	const auto SurfaceName = [this](int32 Index) { return Biomes->GetSurfaceName(Index); };

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* const PlayerController = It->Get();
		if (!PlayerController || !PlayerController->IsLocalController())
		{
			continue;
		}

		FVector ViewLocation;
		FRotator ViewRotation;
		PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

		FRafBiomePoint View;
		MakePoint(ViewLocation, FVector::UpVector, View);
		FRafBiomeWeights Zones;
		FRafBiomeWeights ViewBiomes;
		Biomes->GetZoneWeights(View, Zones);
		Biomes->GetBiomeWeights(View, ViewBiomes);
		const FVector2D MapValues = Biomes->GetMapValues(ViewLocation.X, ViewLocation.Y);

		FString Text = FString::Printf(TEXT("%s view at depth %.1f m, zone %s\n    temperature %.2f, richness %.2f, in a cave %.0f%%, biome %s"),
			Tag, Biomes->GetDepth(ViewLocation.Z) / 100.0, *RafBiomes::FormatWeights(Zones, ZoneName),
			MapValues.X, MapValues.Y, Biomes->GetCaveAmount(View) * 100.0, *RafBiomes::FormatWeights(ViewBiomes, BiomeName));

		// Terrain chunks are WorldStatic. Object queries report everything along the line, so the view finds the
		// terrain through the vehicle around it.
		TArray<FHitResult> Hits;
		const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * RafBiomes::DebugTraceLength;
		World->LineTraceMultiByObjectType(Hits, ViewLocation, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(RafBiomesDebug), true));
		const FHitResult* TerrainHit = nullptr;
		for (const FHitResult& Hit : Hits)
		{
			if (Cast<ARafWorldGenerator>(Hit.GetActor()))
			{
				TerrainHit = &Hit;
				break;
			}
		}

		if (TerrainHit)
		{
			FRafBiomePoint Ground;
			MakePoint(TerrainHit->ImpactPoint, TerrainHit->ImpactNormal, Ground);
			FRafBiomeWeights GroundBiomes;
			FRafBiomeWeights GroundSurfaces;
			Biomes->GetBiomeWeights(Ground, GroundBiomes);
			Biomes->GetSurfaceWeights(Ground, GroundSurfaces);
			const double Slope = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(static_cast<double>(Ground.Normal.Z), -1.0, 1.0)));

			Text += FString::Printf(TEXT("\n    terrain %.1f m ahead at depth %.1f m: slope %.0f deg, ground shape %+.1f m, in a cave %.0f%%\n    biome %s\n    surface %s"),
				TerrainHit->Distance / 100.0, Biomes->GetDepth(TerrainHit->ImpactPoint.Z) / 100.0, Slope, Ground.GroundShape / 100.0,
				Biomes->GetCaveAmount(Ground) * 100.0, *RafBiomes::FormatWeights(GroundBiomes, BiomeName),
				*RafBiomes::FormatWeights(GroundSurfaces, SurfaceName));

			DrawDebugPoint(World, TerrainHit->ImpactPoint, 12.0f, FColor::Yellow);
			DrawDebugLine(World, TerrainHit->ImpactPoint, TerrainHit->ImpactPoint + TerrainHit->ImpactNormal * 100.0, FColor::Yellow);
		}
		else
		{
			Text += FString::Printf(TEXT("\n    no terrain within %.0f m ahead"), RafBiomes::DebugTraceLength / 100.0);
		}

		Show(FColor::Cyan, Text);
	}

	// a legend for the debug view, each name in its color
	const ERafBiomeView PaintView = GetRequestedView();
	TArray<TPair<FString, int32>> Legend;
	switch (PaintView)
	{
	case ERafBiomeView::SurfaceIds:
		for (int32 Index = 0; Index < Biomes->GetNumSurfaces(); ++Index)
		{
			Legend.Emplace(Biomes->GetSurfaceName(Index), Biomes->GetColumn(PaintView, Index));
		}
		break;
	case ERafBiomeView::Biomes:
		for (int32 Index = 0; Index < Biomes->GetNumBiomes(); ++Index)
		{
			Legend.Emplace(Biomes->GetBiomeName(Index), Biomes->GetColumn(PaintView, Index));
		}
		break;
	case ERafBiomeView::Zones:
		for (int32 Index = 0; Index < Biomes->GetNumZones(); ++Index)
		{
			Legend.Emplace(Biomes->GetZoneName(Index), Biomes->GetColumn(PaintView, Index));
		}
		break;
	case ERafBiomeView::Caves:
		Legend.Emplace(TEXT("seafloor"), Biomes->GetColumn(PaintView, 0));
		Legend.Emplace(TEXT("cave"), Biomes->GetColumn(PaintView, 1));
		break;
	default:
		break;
	}
	if (!Legend.IsEmpty())
	{
		Legend.Emplace(TEXT("nothing covers it (missing)"), FRafBiomeField::MissingColumn);
		for (const TPair<FString, int32>& Entry : Legend)
		{
			Show(Biomes->GetColumnColor(Entry.Value).ToFColor(true), FString::Printf(TEXT("    %s"), *Entry.Key));
		}
	}
#endif
}
