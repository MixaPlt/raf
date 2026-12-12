#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "RafMegastructureGridView.generated.h"

class ARafMegastructureModule;
struct FRafMegastructureSocket;
struct FRafPlacedLayout;

/**
 *  What shows a megastructure grid, in the grid's own space: cells as boxes, sockets as circles on their faces with a
 *  line toward a shaft's side, and inserts as smaller circles inside them. The editor views and the grid's debug view
 *  draw it.
 */
struct FRafGridView
{
	/** A circle on a face */
	struct FCircle
	{
		FVector Center;
		FVector AxisA;
		FVector AxisB;
		double Radius = 0.0;
		FColor Color;
	};

	/** A line, from a shaft's socket toward its side */
	struct FLine
	{
		FVector Start;
		FVector End;
		FColor Color;
	};

	/** The cells, each drawn as its box */
	TArray<FIntVector> Cells;

	TArray<FCircle> Circles;
	TArray<FLine> Lines;

	/** How many sockets it shows, and how many of those connect */
	int32 SocketCount = 0;
	int32 ConnectedCount = 0;

	/** A module's own cells and sockets, its sockets white */
	explicit FRafGridView(const ARafMegastructureModule& Module);

	/** A placed layout: sockets green where they connect and red where they're open, with a yellow circle where an insert stands */
	explicit FRafGridView(const FRafPlacedLayout& Layout);

	/** Returns the box around its cells, in the grid's space, or an invalid box without cells */
	FBox GetBounds() const;

	/** The cells' color */
	static const FColor CellColor;

	/** Returns a cell's box, in the grid's space */
	static FBox GetCellBox(const FIntVector& Cell);

private:

	/** Adds a socket's circle, and an insert's and a shaft's side line where it has them */
	void AddSocket(const FRafMegastructureSocket& Socket, const FColor& Color, bool bInsert);
};

/**
 *  Draws its owner's grid in editor viewports, over everything: a module's cells and sockets in its Blueprint, and a
 *  modular megastructure's layout wherever it's placed or edited. It exists only in the editor and is hidden in play.
 */
UCLASS(ClassGroup=(Raf), hidecategories=(Object, LOD, Lighting, Collision, Physics, Rendering, Mobility, Cooking, Navigation, HLOD, Tags, AssetUserData, Activation, Sockets, TextureStreaming, VirtualTexture))
class URafMegastructureGridViewComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:

	/** Constructor */
	URafMegastructureGridViewComponent();

	//~ UPrimitiveComponent
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:

	/** Returns its owner's grid, or none for an owner that has no grid */
	TOptional<FRafGridView> MakeView() const;
};
