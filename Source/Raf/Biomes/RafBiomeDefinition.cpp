#include "RafBiomeDefinition.h"

FText URafBiomeDefinition::GetDisplayName() const
{
	return DisplayName.IsEmpty() ? FText::FromString(GetName()) : DisplayName;
}
