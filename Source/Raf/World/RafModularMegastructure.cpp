#include "RafModularMegastructure.h"
#include "Raf.h"
#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

void ARafModularMegastructure::BeginPlay()
{
	// first, so the modules exist when their saved state is read
	if (HasAuthority())
	{
		SpawnModules();
	}

	Super::BeginPlay();
}

void ARafModularMegastructure::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed)
	{
		for (ARafMegastructureModule* const Module : Modules)
		{
			if (IsValid(Module))
			{
				Module->Destroy();
			}
		}
	}
	Modules.Reset();

	Super::EndPlay(EndPlayReason);
}

void ARafModularMegastructure::SpawnModules()
{
	for (int32 Index = 0; Index < Layout.Num(); ++Index)
	{
		const FRafMegastructureModulePlacement& Placement = Layout[Index];
		if (!Placement.ModuleClass)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: module %d of its layout has no class, so it's left out."), *GetName(), Index);
			continue;
		}

		// A mount of its own, since the megastructure's saved state names a module's after its mount. It replicates,
		// so clients have it to attach the module to. It stays at the root, so the module's place relative to it is
		// its place in the megastructure.
		USceneComponent* const Mount = NewObject<USceneComponent>(this, *FString::Printf(TEXT("Module_%d"), Index));
		Mount->SetupAttachment(Root);
		Mount->SetIsReplicated(true);
		Mount->RegisterComponent();

		// the megastructure owns it, so it's relevant wherever the megastructure is
		FActorSpawnParameters Parameters;
		Parameters.Owner = this;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ARafMegastructureModule* const Module = GetWorld()->SpawnActor<ARafMegastructureModule>(Placement.ModuleClass, Placement.Transform * GetActorTransform(), Parameters);
		if (!Module)
		{
			UE_LOG(LogRaf, Warning, TEXT("%s: couldn't spawn %s, module %d of its layout."), *GetName(), *GetNameSafe(Placement.ModuleClass), Index);
			continue;
		}
		Module->AttachToComponent(Mount, FAttachmentTransformRules::KeepWorldTransform);
		Modules.Add(Module);
	}
}
