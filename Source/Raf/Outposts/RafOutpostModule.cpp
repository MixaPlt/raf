#include "RafOutpostModule.h"
#include "RafOutpostGridView.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "RafOutpostModule"

ARafOutpostModule::ARafOutpostModule()
{
#if WITH_EDITORONLY_DATA
	GridView = CreateEditorOnlyDefaultSubobject<URafOutpostGridViewComponent>(TEXT("GridView"));
	if (GridView)
	{
		GridView->SetupAttachment(Root);
	}
#endif
}

void ARafOutpostModule::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

#if WITH_EDITORONLY_DATA
	if (GridView)
	{
		GridView->MarkRenderStateDirty();
	}
#endif
}

#if WITH_EDITOR
EDataValidationResult ARafOutpostModule::IsDataValid(FDataValidationContext& Context) const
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
		const FRafOutpostSocket& Socket = Sockets[Index];
		const FText Name = FText::Format(LOCTEXT("SocketName", "Socket {0}"), Index);
		if (!Footprint.Contains(Socket.Cell))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketOutside", "{0} is on cell {1}, outside the footprint."), Name, FText::FromString(Socket.Cell.ToString())));
		}
		else if (Footprint.Contains(Socket.Cell + RafOutpostGrid::GetFaceOffset(Socket.Face)))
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
		if (Socket.Type->bHasSide && !RafOutpostGrid::IsWallFace(Socket.Side))
		{
			Context.AddError(FText::Format(LOCTEXT("SocketBadSide", "{0}'s Side isn't a wall face."), Name));
		}
	}

	return CombineDataValidationResults(Super::IsDataValid(Context), Context.GetNumErrors() > ErrorsBefore ? EDataValidationResult::Invalid : EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
