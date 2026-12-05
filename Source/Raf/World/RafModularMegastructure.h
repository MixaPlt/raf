#pragma once

#include "CoreMinimal.h"
#include "RafMegastructure.h"
#include "RafModularMegastructure.generated.h"

class ARafMegastructureModule;

/** One module of a modular megastructure's layout: which module, and where it stands */
USTRUCT(BlueprintType)
struct FRafMegastructureModulePlacement
{
	GENERATED_BODY()

	/** The module to spawn */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	TSubclassOf<ARafMegastructureModule> ModuleClass;

	/** Where the module stands, relative to the megastructure */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Module")
	FTransform Transform;
};

/**
 *  A megastructure built from modules (ARafMegastructureModule). Its Layout lists them; a Blueprint sets it by hand
 *  until generation fills it.
 *
 *  The server spawns the modules when it begins play, each attached to a mount of its own, Module_<index>, so the
 *  megastructure's saved state keeps each module's under that name. The modules replicate, so clients and late
 *  joiners get them without knowing the layout.
 */
UCLASS(Abstract)
class ARafModularMegastructure : public ARafMegastructure
{
	GENERATED_BODY()

protected:

	/** The modules it is built from. A module's index names its saved state, so reordering the list loses that. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Megastructure")
	TArray<FRafMegastructureModulePlacement> Layout;

	/** On the server, spawns the modules */
	virtual void BeginPlay() override;

	/** On the server, destroys its modules with it */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	/** Spawns each module of the layout on a mount of its own */
	void SpawnModules();

	/** The modules the server spawned */
	UPROPERTY(Transient)
	TArray<TObjectPtr<ARafMegastructureModule>> Modules;
};
