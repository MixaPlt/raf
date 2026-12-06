#include "RafMegastructureModule.h"
#include "Components/SceneComponent.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafMegastructureModule"

ARafMegastructureModule::ARafMegastructureModule()
{
	PrimaryActorTick.bCanEverTick = false;

	// Replicates so clients get the module and its state, wherever its megastructure, its owner, is relevant. It
	// never moves, so its movement doesn't replicate.
	bReplicates = true;
	bNetUseOwnerRelevancy = true;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.0f);

	// Movable, like the megastructure's root it attaches under
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Root);
}

#if WITH_EDITOR
EDataValidationResult ARafMegastructureModule::IsDataValid(FDataValidationContext& Context) const
{
	const uint32 ErrorsBefore = Context.GetNumErrors();

	if (!Footprint.Contains(FIntVector::ZeroValue))
	{
		Context.AddError(LOCTEXT("NoOriginCell", "Footprint doesn't have the origin cell (0,0,0)."));
	}
	for (int32 Index = 0; Index < Footprint.Num(); ++Index)
	{
		if (Footprint.Find(Footprint[Index]) != Index)
		{
			Context.AddError(FText::Format(LOCTEXT("RepeatedCell", "Footprint has cell {0} twice."), FText::FromString(Footprint[Index].ToString())));
		}
	}

	for (int32 Index = 0; Index < Sockets.Num(); ++Index)
	{
		const FRafMegastructureSocket& Socket = Sockets[Index];
		const FText Name = FText::Format(LOCTEXT("SocketName", "Socket {0}"), Index);
		if (!Footprint.Contains(Socket.Cell))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketOutside", "{0} is on cell {1}, outside the footprint."), Name, FText::FromString(Socket.Cell.ToString())));
		}
		else if (Footprint.Contains(Socket.Cell + RafMegastructureGrid::GetFaceOffset(Socket.Face)))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketInside", "{0} is on a face between two of the module's own cells."), Name));
		}
		for (int32 Other = 0; Other < Index; ++Other)
		{
			if (Sockets[Other].Cell == Socket.Cell && Sockets[Other].Face == Socket.Face)
			{
				Context.AddError(FText::Format(LOCTEXT("SocketsShareFace", "{0} is on the same face as socket {1}."), Name, Other));
			}
		}
		if (!Socket.Type)
		{
			Context.AddError(FText::Format(LOCTEXT("SocketNoType", "{0} has no Type."), Name));
			continue;
		}
		if (!Socket.Type->AllowsFace(Socket.Face))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketWrongFace", "{0} is on a face its type, {1}, doesn't allow."), Name, FText::FromString(Socket.Type->GetName())));
		}
		if (Socket.Type->bHasSide && !RafMegastructureGrid::IsWallFace(Socket.Side))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketBadSide", "{0}'s Side isn't a wall face."), Name));
		}
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
