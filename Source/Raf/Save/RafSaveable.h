#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RafSaveable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class URafSaveable : public UInterface
{
	GENERATED_BODY()
};

/**
 *  Optional hook for actors and components whose state the world save keeps in SaveGame fields
 *  (UPROPERTY(SaveGame), or the SaveGame checkbox on a Blueprint variable).
 *
 *  The world save calls OnRafLoaded on the server after it restored those fields. C++ RepNotifies don't run on the
 *  server, so do here what the object does when the same fields replicate, such as broadcasting its change event.
 *  Clients get the restored values through replication as usual, so nothing extra runs there.
 */
class IRafSaveable
{
	GENERATED_BODY()

public:

	/** Called on the server after the world save restored this object's SaveGame fields */
	UFUNCTION(BlueprintNativeEvent, Category="Save")
	void OnRafLoaded();
};
