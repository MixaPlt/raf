#include "RafItemStack.h"
#include "RafItemDefinition.h"

int32 FRafItemStack::GetMaxStackSize() const
{
	return Item ? Item->GetMaxStackSize() : 0;
}

FString FRafItemStack::ToString() const
{
	if (IsEmpty())
	{
		return TEXT("(empty)");
	}

	return FString::Printf(TEXT("%s x%d"), *Item->GetDisplayName().ToString(), Count);
}
