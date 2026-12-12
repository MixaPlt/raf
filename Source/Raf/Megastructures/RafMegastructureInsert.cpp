#include "RafMegastructureInsert.h"
#include "RafMegastructureGrid.h"
#include "Components/SceneComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafMegastructureInsert"

ARafMegastructureInsert::ARafMegastructureInsert()
{
	PrimaryActorTick.bCanEverTick = false;

	// Replicates as modules do: wherever its megastructure, its owner, is relevant, with its state. It never moves.
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);

	// Movable, like the megastructure's root it attaches under
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}

bool ARafMegastructureInsert::Fits(const URafMegastructureSocketType* A, const URafMegastructureSocketType* B) const
{
	if (!Type || (!A && !B))
	{
		return false;
	}
	if (IsAdapter())
	{
		return (A == Type && B == OtherType) || (A == OtherType && B == Type);
	}
	return (!A || A == Type) && (!B || B == Type);
}

#if WITH_EDITOR
EDataValidationResult ARafMegastructureInsert::IsDataValid(FDataValidationContext& Context) const
{
	const uint32 ErrorsBefore = Context.GetNumErrors();

	if (!Type)
	{
		Context.AddError(LOCTEXT("NoType", "The insert has no Type."));
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
