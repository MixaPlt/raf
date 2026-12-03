#include "RafSurfaceDefinition.h"

FText URafSurfaceDefinition::GetDisplayName() const
{
	return DisplayName.IsEmpty() ? FText::FromString(GetName()) : DisplayName;
}
