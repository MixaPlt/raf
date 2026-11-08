#include "RafItemDefinition.h"

const FPrimaryAssetType URafItemDefinition::PrimaryAssetType(TEXT("RafItem"));

FText URafItemDefinition::GetDisplayName() const
{
	return DisplayName.IsEmpty() ? FText::FromName(GetFName()) : DisplayName;
}

FPrimaryAssetId URafItemDefinition::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(PrimaryAssetType, GetFName());
}
