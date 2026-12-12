#include "RafMegastructureInsert.h"
#include "RafMegastructureGrid.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafMegastructureInsert"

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
