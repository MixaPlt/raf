#include "RafWorldRecipe.h"
#include "Engine/World.h"
#include "Misc/Crc.h"
#include "StructUtils/InstancedStruct.h"
#include "StructUtils/InstancedStructContainer.h"
#include "StructUtils/PropertyBag.h"
#include "UObject/AnsiStrProperty.h"
#include "UObject/PropertyOptional.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"
#include "UObject/Utf8StrProperty.h"

namespace RafWorldRecipePrivate
{
	uint32 HashValue(const FProperty& Property, const void* Value, uint32 Crc);

	/** Returns Crc with Count folded in: a container's elements or a text's characters, so where one ends counts */
	uint32 HashCount(int32 Count, uint32 Crc)
	{
		return FCrc::MemCrc32(&Count, sizeof(Count), Crc);
	}

	/** Returns Crc with Text folded in, after its length */
	uint32 HashText(const FString& Text, uint32 Crc)
	{
		return FCrc::StrCrc32(*Text, HashCount(Text.Len(), Crc));
	}

	/**
	 *  Returns Text, made of names or paths, as every machine spells it: without the prefix PIE gives each window's copy
	 *  of a level, and in lower case, since the spelling an FName keeps can differ between the editor and a packaged game
	 */
	FString NormalizeNames(const FString& Text)
	{
		return UWorld::RemovePIEPrefix(Text).ToLower();
	}

	/**
	 *  Returns Crc with every property of Struct, read from Data, folded in, in declaration order: each one's name, then
	 *  the value of each of its elements, so a fixed-size array counts whole. Editor-only, transient and deprecated
	 *  properties stay out, since a packaged game doesn't have them or doesn't keep them. A struct that writes its own
	 *  text may keep state outside its properties, so that text goes in too.
	 */
	uint32 HashStruct(const UStruct& Struct, const void* Data, uint32 Crc)
	{
		for (TFieldIterator<FProperty> It(&Struct); It; ++It)
		{
			const FProperty* const Property = *It;
			if (Property->HasAnyPropertyFlags(CPF_EditorOnly | CPF_Transient | CPF_Deprecated))
			{
				continue;
			}
			// in lower case, since the spelling an FName keeps can differ between the editor and a packaged game
			Crc = FCrc::StrCrc32(*Property->GetName().ToLower(), Crc);
			for (int32 Index = 0; Index < Property->ArrayDim; ++Index)
			{
				Crc = HashValue(*Property, Property->ContainerPtrToValuePtr<void>(Data, Index), Crc);
			}
		}
		const UScriptStruct* const ScriptStruct = Cast<UScriptStruct>(&Struct);
		if (ScriptStruct && (ScriptStruct->StructFlags & STRUCT_ExportTextItemNative))
		{
			FString Text;
			ScriptStruct->ExportText(Text, Data, Data, nullptr, PPF_None, nullptr);
			Crc = HashText(NormalizeNames(Text), Crc);
		}
		return Crc;
	}

	/**
	 *  Returns Crc with the struct of type Type at Memory folded in, type first, for the instanced structs, which keep
	 *  their type and contents outside their properties. A property bag's type is named after a hash that differs
	 *  between processes, so it goes in as a fixed tag, and the bag's properties tell bags apart.
	 */
	uint32 HashInstance(const UScriptStruct* Type, const uint8* Memory, uint32 Crc)
	{
		if (!Type || !Memory)
		{
			return HashText(FString(), Crc);
		}
		Crc = HashText(Type->IsA<UPropertyBag>() ? FString(TEXT("propertybag")) : Type->GetPathName().ToLower(), Crc);
		return HashStruct(*Type, Memory, Crc);
	}

	/**
	 *  Returns Crc with one value of Property, at Value, folded in. Bools, numbers and enums go in as their bytes, and
	 *  structs, instanced structs, containers, optionals and instanced subobjects value by value, so no number goes
	 *  through text, which keeps only six decimals of a float. The rest go in as text: strings as they are, and names
	 *  and paths as every machine spells them.
	 */
	uint32 HashValue(const FProperty& Property, const void* Value, uint32 Crc)
	{
		if (const FBoolProperty* const BoolProperty = CastField<FBoolProperty>(&Property))
		{
			const uint8 Bool = BoolProperty->GetPropertyValue(Value) ? 1 : 0;
			return FCrc::MemCrc32(&Bool, sizeof(Bool), Crc);
		}
		if (const FEnumProperty* const EnumProperty = CastField<FEnumProperty>(&Property))
		{
			// by value, which every machine running the same build agrees on, rather than by name
			return HashValue(*EnumProperty->GetUnderlyingProperty(), Value, Crc);
		}
		if (Property.IsA<FNumericProperty>())
		{
			return FCrc::MemCrc32(Value, Property.GetElementSize(), Crc);
		}
		if (const FStructProperty* const StructProperty = CastField<FStructProperty>(&Property))
		{
			if (StructProperty->Struct == FInstancedStruct::StaticStruct())
			{
				const FInstancedStruct& Instanced = *static_cast<const FInstancedStruct*>(Value);
				return HashInstance(Instanced.GetScriptStruct(), Instanced.GetMemory(), Crc);
			}
			if (StructProperty->Struct == FInstancedStructContainer::StaticStruct())
			{
				const FInstancedStructContainer& Container = *static_cast<const FInstancedStructContainer*>(Value);
				Crc = HashCount(Container.Num(), Crc);
				for (int32 Index = 0; Index < Container.Num(); ++Index)
				{
					const FConstStructView Item = Container[Index];
					Crc = HashInstance(Item.GetScriptStruct(), Item.GetMemory(), Crc);
				}
				return Crc;
			}
			return HashStruct(*StructProperty->Struct, Value, Crc);
		}
		if (const FArrayProperty* const ArrayProperty = CastField<FArrayProperty>(&Property))
		{
			FScriptArrayHelper Array(ArrayProperty, Value);
			Crc = HashCount(Array.Num(), Crc);
			for (int32 Index = 0; Index < Array.Num(); ++Index)
			{
				Crc = HashValue(*ArrayProperty->Inner, Array.GetRawPtr(Index), Crc);
			}
			return Crc;
		}
		if (const FSetProperty* const SetProperty = CastField<FSetProperty>(&Property))
		{
			const FScriptSetHelper Set(SetProperty, Value);
			Crc = HashCount(Set.Num(), Crc);
			for (FScriptSetHelper::FIterator It(Set); It; ++It)
			{
				Crc = HashValue(*SetProperty->ElementProp, Set.GetElementPtr(It), Crc);
			}
			return Crc;
		}
		if (const FMapProperty* const MapProperty = CastField<FMapProperty>(&Property))
		{
			const FScriptMapHelper Map(MapProperty, Value);
			Crc = HashCount(Map.Num(), Crc);
			for (FScriptMapHelper::FIterator It(Map); It; ++It)
			{
				Crc = HashValue(*MapProperty->KeyProp, Map.GetKeyPtr(It), Crc);
				Crc = HashValue(*MapProperty->ValueProp, Map.GetValuePtr(It), Crc);
			}
			return Crc;
		}
		if (const FOptionalProperty* const OptionalProperty = CastField<FOptionalProperty>(&Property))
		{
			const void* const Inner = OptionalProperty->GetValuePointerForReadIfSet(Value);
			const uint8 bIsSet = Inner ? 1 : 0;
			Crc = FCrc::MemCrc32(&bIsSet, sizeof(bIsSet), Crc);
			return Inner ? HashValue(*OptionalProperty->GetValueProperty(), Inner, Crc) : Crc;
		}
		const FObjectPropertyBase* const ObjectProperty = CastField<FObjectPropertyBase>(&Property);
		if (ObjectProperty && ObjectProperty->HasAnyPropertyFlags(CPF_InstancedReference))
		{
			// an instanced subobject is part of the settings, so its class and contents count, not where it lives
			const UObject* const Object = ObjectProperty->GetObjectPropertyValue(Value);
			Crc = HashText(Object ? Object->GetClass()->GetPathName().ToLower() : FString(), Crc);
			return Object ? HashStruct(*Object->GetClass(), Object, Crc) : Crc;
		}
		FString Text;
		Property.ExportText_Direct(Text, Value, Value, nullptr, PPF_None);
		const bool bString = Property.IsA<FStrProperty>() || Property.IsA<FUtf8StrProperty>() || Property.IsA<FAnsiStrProperty>()
			|| Property.IsA<FTextProperty>();
		return HashText(bString ? Text : NormalizeNames(Text), Crc);
	}
}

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
	Corrected.CaveEdgeEraseChance = FMath::Clamp(Corrected.CaveEdgeEraseChance, 0.0f, 1.0f);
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
	Corrected.MegastructureSpacing = FMath::Clamp(Corrected.MegastructureSpacing, 10000.0f, 10000000.0f);
	Corrected.MegastructureChance = FMath::Clamp(Corrected.MegastructureChance, 0.0f, 1.0f);
	Corrected.MegastructurePocketSize = Corrected.MegastructurePocketSize.ComponentMax(FVector(100.0));
	return Corrected;
}

uint32 FRafWorldRecipe::MakeHash() const
{
	const int32 Sizes[3] = { GeneratorVersion, ChunkSize, CellSize };
	return RafWorldRecipePrivate::HashStruct(*FRafTerrainSettings::StaticStruct(), &Terrain, FCrc::MemCrc32(Sizes, sizeof(Sizes)));
}
