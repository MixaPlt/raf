#include "RafSaveTypes.h"

FRafSaveId FRafSaveId::ForPlaced(FName Name)
{
	FRafSaveId Id;
	Id.PlacedName = Name;
	return Id;
}

FRafSaveId FRafSaveId::ForSpawned(const FGuid& Guid)
{
	FRafSaveId Id;
	Id.SpawnedId = Guid;
	return Id;
}

FString FRafSaveId::ToString() const
{
	if (IsPlaced())
	{
		return PlacedName.ToString();
	}

	return SpawnedId.IsValid() ? FString::Printf(TEXT("spawned %s"), *SpawnedId.ToString()) : FString(TEXT("none"));
}
