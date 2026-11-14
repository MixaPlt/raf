#include "RafWorldRecipe.h"
#include "Misc/Crc.h"
#include "UObject/UnrealType.h"

FRafWorldRecipe::FRafWorldRecipe(int32 InSeed, const FRafTerrainSettings& InTerrain, const FRafTerrainGrid& Grid)
	: Seed(InSeed)
	, Terrain(CorrectTerrain(InTerrain))
	, ChunkSize(Grid.ChunkSize)
	, CellSize(Grid.CellSize)
{
	Hash = MakeHash();
}

FRafTerrainSettings FRafWorldRecipe::CorrectTerrain(const FRafTerrainSettings& InTerrain)
{
	FRafTerrainSettings Corrected = InTerrain;

	// ClampMin and ClampMax only apply in the details panel, so guard against values set from code or config
	Corrected.HillSize = FMath::Max(Corrected.HillSize, 1.0f);
	Corrected.HillLayers = FMath::Clamp(Corrected.HillLayers, 1, 10);
	Corrected.HillRoughness = FMath::Clamp(Corrected.HillRoughness, 0.0f, 1.0f);
	Corrected.MountainSize = FMath::Max(Corrected.MountainSize, 1.0f);
	Corrected.MountainRegionSize = FMath::Max(Corrected.MountainRegionSize, 1.0f);
	Corrected.MountainCoverage = FMath::Clamp(Corrected.MountainCoverage, 0.0f, 1.0f);
	Corrected.CaveCellSize = FMath::Max(Corrected.CaveCellSize, 100.0f);
	Corrected.CaveCellHeight = FMath::Max(Corrected.CaveCellHeight, 100.0f);
	Corrected.CaveMinPointSpacing = FMath::Clamp(Corrected.CaveMinPointSpacing, 0.0f, 1.0f);
	Corrected.CaveHollowCellChance = FMath::Clamp(Corrected.CaveHollowCellChance, 0.0f, 1.0f);
	Corrected.CaveHollowCellRoof = FMath::Max(Corrected.CaveHollowCellRoof, 0.0f);
	Corrected.CaveHollowMouthRounding = FMath::Clamp(Corrected.CaveHollowMouthRounding, 0.0f, 2.0f);
	Corrected.CaveMinDepth = FMath::Max(Corrected.CaveMinDepth, 0.0f);
	Corrected.CaveEndLength = FMath::Max(Corrected.CaveEndLength, 0.0f);
	Corrected.CaveMinRadius = FMath::Max(Corrected.CaveMinRadius, 10.0f);
	Corrected.CaveMaxRadius = FMath::Max(Corrected.CaveMaxRadius, Corrected.CaveMinRadius);
	Corrected.CaveMeander = FMath::Clamp(Corrected.CaveMeander, 0.0f, 0.5f);
	Corrected.CaveTurnDistance = FMath::Max(Corrected.CaveTurnDistance, 100.0f);
	Corrected.CaveWallRoughness = FMath::Clamp(Corrected.CaveWallRoughness, 0.0f, 1.0f);
	Corrected.CaveWallRidgeSize = FMath::Max(Corrected.CaveWallRidgeSize, 100.0f);
	Corrected.CaveEdgeRounding = FMath::Max(Corrected.CaveEdgeRounding, 0.0f);
	return Corrected;
}

uint32 FRafWorldRecipe::MakeHash() const
{
	const int32 Sizes[3] = { GeneratorVersion, ChunkSize, CellSize };
	uint32 Result = FCrc::MemCrc32(Sizes, sizeof(Sizes));
	for (TFieldIterator<FProperty> It(FRafTerrainSettings::StaticStruct()); It; ++It)
	{
		const FProperty* const Property = *It;
		// in lower case, since the spelling an FName keeps can differ between the editor and a packaged game
		Result = FCrc::StrCrc32(*Property->GetName().ToLower(), Result);
		const void* const Value = Property->ContainerPtrToValuePtr<void>(&Terrain);
		if (const FBoolProperty* const BoolProperty = CastField<FBoolProperty>(Property))
		{
			const uint8 Bool = BoolProperty->GetPropertyValue(Value) ? 1 : 0;
			Result = FCrc::MemCrc32(&Bool, sizeof(Bool), Result);
		}
		else if (Property->IsA<FNumericProperty>())
		{
			Result = FCrc::MemCrc32(Value, Property->GetElementSize(), Result);
		}
		else
		{
			FString Text;
			Property->ExportText_Direct(Text, Value, Value, nullptr, PPF_None);
			Result = FCrc::StrCrc32(*Text, Result);
		}
	}
	return Result;
}
