#include "RafOutpostGridView.h"
#include "RafOutpostGrid.h"
#include "RafOutpostModule.h"
#include "RafOutpost.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "PrimitiveDrawingUtils.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneView.h"

const FColor FRafGridView::CellColor(90, 160, 255);

FRafGridView::FRafGridView(const ARafOutpostModule& Module)
{
	Cells = Module.GetFootprint();
	for (const FRafOutpostSocket& Socket : Module.GetSockets())
	{
		++SocketCount;
		AddSocket(Socket, FColor::White, false);
	}
}

FRafGridView::FRafGridView(const FRafPlacedLayout& Layout)
{
	Layout.ModuleByCell.GetKeys(Cells);
	for (const TPair<FIntVector, FRafPlacedLayout::FFace>& Pair : Layout.Faces)
	{
		const FRafPlacedLayout::FFace& Face = Pair.Value;
		const bool bConnected = Face.IsConnected();
		for (const FRafPlacedLayout::FSocket& Entry : Face.Sockets)
		{
			if (Entry.Module != INDEX_NONE)
			{
				++SocketCount;
				ConnectedCount += bConnected ? 1 : 0;
				AddSocket(Entry.Socket, bConnected ? FColor::Green : FColor::Red, Face.Insert != nullptr);
			}
		}
	}
}

FBox FRafGridView::GetBounds() const
{
	FBox Bounds(ForceInit);
	for (const FIntVector& Cell : Cells)
	{
		Bounds += GetCellBox(Cell);
	}
	return Bounds;
}

FBox FRafGridView::GetCellBox(const FIntVector& Cell)
{
	const FVector Center = RafOutpostGrid::GetCellCenter(Cell);
	return FBox(Center - FVector(RafOutpostGrid::CellSize * 0.5), Center + FVector(RafOutpostGrid::CellSize * 0.5));
}

void FRafGridView::AddSocket(const FRafOutpostSocket& Socket, const FColor& Color, bool bInsert)
{
	using namespace RafOutpostGrid;

	// on the face, a little inside the cell, so two that meet both show
	const FVector Normal(GetFaceOffset(Socket.Face));
	const FVector Center = GetCellCenter(Socket.Cell) + Normal * (CellSize * 0.5 - 5.0);
	const FVector AxisA = IsWallFace(Socket.Face) ? FVector::UpVector : FVector::ForwardVector;
	const FVector AxisB = FVector::CrossProduct(Normal, AxisA);
	Circles.Add({ Center, AxisA, AxisB, 60.0, Color });
	if (bInsert)
	{
		Circles.Add({ Center, AxisA, AxisB, 40.0, FColor::Yellow });
	}
	if (Socket.Type && Socket.Type->bHasSide)
	{
		Lines.Add({ Center, Center + FVector(GetFaceOffset(Socket.Side)) * 100.0, Color });
	}
}

namespace
{
	/** Draws a grid view in its component's space, over everything */
	class FRafGridViewSceneProxy final : public FPrimitiveSceneProxy
	{
	public:

		FRafGridViewSceneProxy(const UPrimitiveComponent* Component, FRafGridView&& InView)
			: FPrimitiveSceneProxy(Component)
			, View(MoveTemp(InView))
		{
		}

		virtual SIZE_T GetTypeHash() const override
		{
			static size_t UniquePointer;
			return reinterpret_cast<size_t>(&UniquePointer);
		}

		virtual uint32 GetMemoryFootprint() const override
		{
			return sizeof(*this) + GetAllocatedSize() + View.Cells.GetAllocatedSize() + View.Circles.GetAllocatedSize() + View.Lines.GetAllocatedSize();
		}

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* SceneView) const override
		{
			FPrimitiveViewRelevance Relevance;
			Relevance.bDrawRelevance = IsShown(SceneView);
			Relevance.bDynamicRelevance = true;
			return Relevance;
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& ViewFamily, uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const FMatrix& ToWorld = GetLocalToWorld();
			for (int32 ViewIndex = 0; ViewIndex < Views.Num(); ++ViewIndex)
			{
				if (!(VisibilityMap & (1 << ViewIndex)))
				{
					continue;
				}
				FPrimitiveDrawInterface* const PDI = Collector.GetPDI(ViewIndex);
				for (const FIntVector& Cell : View.Cells)
				{
					DrawWireBox(PDI, ToWorld, FRafGridView::GetCellBox(Cell), FRafGridView::CellColor, SDPG_Foreground, 2.0f);
				}
				for (const FRafGridView::FCircle& Circle : View.Circles)
				{
					DrawCircle(PDI, ToWorld.TransformPosition(Circle.Center), ToWorld.TransformVector(Circle.AxisA).GetSafeNormal(),
						ToWorld.TransformVector(Circle.AxisB).GetSafeNormal(), Circle.Color, Circle.Radius, 24, SDPG_Foreground, 3.0f);
				}
				for (const FRafGridView::FLine& Line : View.Lines)
				{
					PDI->DrawLine(ToWorld.TransformPosition(Line.Start), ToWorld.TransformPosition(Line.End), Line.Color, SDPG_Foreground, 3.0f);
				}
			}
		}

	private:

		FRafGridView View;
	};
}

URafOutpostGridViewComponent::URafOutpostGridViewComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bHiddenInGame = true;
	bIsEditorOnly = true;
	bSelectable = false;
	CastShadow = false;
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

FPrimitiveSceneProxy* URafOutpostGridViewComponent::CreateSceneProxy()
{
	// hidden in play, so nothing to draw there
	const UWorld* const World = GetWorld();
	if (!World || World->IsGameWorld())
	{
		return nullptr;
	}
	TOptional<FRafGridView> View = MakeView();
	return View ? new FRafGridViewSceneProxy(this, MoveTemp(*View)) : nullptr;
}

FBoxSphereBounds URafOutpostGridViewComponent::CalcBounds(const FTransform& LocalToWorld) const
{
	const UWorld* const World = GetWorld();
	const TOptional<FRafGridView> View = (World && !World->IsGameWorld()) ? MakeView() : TOptional<FRafGridView>();
	const FBox Box = View ? View->GetBounds() : FBox(ForceInit);
	return Box.IsValid ? FBoxSphereBounds(Box).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0);
}

TOptional<FRafGridView> URafOutpostGridViewComponent::MakeView() const
{
	if (const ARafOutpostModule* const Module = Cast<ARafOutpostModule>(GetOwner()))
	{
		return FRafGridView(*Module);
	}
	if (const ARafOutpost* const Outpost = Cast<ARafOutpost>(GetOwner()))
	{
		return FRafGridView(Outpost->PlaceLayout());
	}
	return {};
}
