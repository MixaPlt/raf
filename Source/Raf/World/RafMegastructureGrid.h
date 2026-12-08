#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "RafMegastructureGrid.generated.h"

class ARafMegastructureInsert;

/** A face of a cell of the megastructure grid. A quarter turn takes PosX to PosY, NegX, NegY and back. */
UENUM(BlueprintType)
enum class ERafGridFace : uint8
{
	PosX,
	NegX,
	PosY,
	NegY,
	Up,
	Down
};

/**
 *  A kind of opening between megastructure modules, such as a wall hatch or a floor shaft. Make one data asset per kind
 *  in Content/World/Megastructures/Sockets and model every module's opening of that kind to the same hole
 *  (MegastructureGrid.md has the holes). Two sockets connect only when they have the same type.
 */
UCLASS(BlueprintType)
class URafMegastructureSocketType : public UDataAsset
{
	GENERATED_BODY()

public:

	/** Whether its sockets may be on a cell's four wall faces */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	bool bOnWalls = true;

	/** Whether its sockets may be on a cell's Up and Down faces */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	bool bOnFloorsAndCeilings = false;

	/** Whether its sockets name a side, which two connected sockets must agree on: a shaft's is where its ladder stands */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	bool bHasSide = false;

	/** Returns whether its sockets may be on Face */
	bool AllowsFace(ERafGridFace Face) const;
};

/** A connection point of a megastructure module: an opening in its hull on one face of one of its cells */
USTRUCT(BlueprintType)
struct FRafMegastructureSocket
{
	GENERATED_BODY()

	/** The cell of the module's footprint the opening is on, relative to its origin cell */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	FIntVector Cell = FIntVector::ZeroValue;

	/** The face of that cell the opening is on */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	ERafGridFace Face = ERafGridFace::PosX;

	/** What kind of opening it is */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	TObjectPtr<URafMegastructureSocketType> Type;

	/** For a type with a side: the wall face the opening's ladder stands toward. Unused otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Socket")
	ERafGridFace Side = ERafGridFace::PosX;
};

/** The grid megastructure modules stand on: 4 m cells, whole quarter turns of yaw, integers only (MegastructureGrid.md) */
namespace RafMegastructureGrid
{
	/** A cell's size along each axis, in cm. Modules are modelled to it. */
	constexpr int32 CellSize = 400;

	/** How far over a cell's bottom its floor is, in cm: it puts a wall hatch's center on the center of the cell's face */
	constexpr int32 FloorHeight = 100;

	/** Returns whether Face is one of the four wall faces */
	bool IsWallFace(ERafGridFace Face);

	/** Returns the face on the other side of the cell */
	ERafGridFace GetOppositeFace(ERafGridFace Face);

	/** Returns the cell offset to the neighbour across Face */
	FIntVector GetFaceOffset(ERafGridFace Face);

	/** Returns whether Face looks along its axis (PosX, PosY, Up) rather than back along it */
	bool IsPositiveFace(ERafGridFace Face);

	/** Returns a key for the face between a cell and its neighbour across Face, the same from either side */
	FIntVector GetFaceKey(const FIntVector& Cell, ERafGridFace Face);

	/** Returns Face after Turns quarter turns of yaw */
	ERafGridFace TurnFace(ERafGridFace Face, int32 Turns);

	/** Returns the cell offset Cell after Turns quarter turns of yaw */
	FIntVector TurnCell(const FIntVector& Cell, int32 Turns);

	/** Returns where a module with its origin cell at Cell, turned Turns quarter turns, stands in its megastructure */
	FTransform MakeTransform(const FIntVector& Cell, int32 Turns);

	/** Returns Socket in the megastructure's cells, for a module with its origin cell at Cell, turned Turns quarter turns */
	FRafMegastructureSocket PlaceSocket(const FRafMegastructureSocket& Socket, const FIntVector& Cell, int32 Turns);

	/** Returns whether two sockets in the megastructure's cells face each other across one face */
	bool Meet(const FRafMegastructureSocket& A, const FRafMegastructureSocket& B);

	/** Returns the center of a cell in its megastructure */
	FVector GetCellCenter(const FIntVector& Cell);

	/** Returns the center of a cell's face in its megastructure, where an insert on that face stands */
	FVector GetFaceCenter(const FIntVector& Cell, ERafGridFace Face);

	/** Returns where an insert on a cell's face stands: X across a wall face, away from the cell, or toward Side on a floor or ceiling */
	FTransform MakeFaceTransform(const FIntVector& Cell, ERafGridFace Face, ERafGridFace Side);

	/**
	 *  Returns whether two sockets in the megastructure's cells connect: they meet, with the same type and, if it has
	 *  one, the same side, or Insert, the insert on their face if any, is an adapter for their two types
	 */
	bool Connect(const FRafMegastructureSocket& A, const FRafMegastructureSocket& B, const ARafMegastructureInsert* Insert = nullptr);
}
