#include "RafMegastructureGrid.h"
#include "RafMegastructureInsert.h"

namespace
{
	// the wall faces in the order a quarter turn of yaw takes them
	constexpr ERafGridFace WallOrder[4] = { ERafGridFace::PosX, ERafGridFace::PosY, ERafGridFace::NegX, ERafGridFace::NegY };

	// how many quarter turns take PosX to a wall face; none for Up and Down
	int32 GetWallTurns(ERafGridFace Face)
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			if (WallOrder[Index] == Face)
			{
				return Index;
			}
		}
		return 0;
	}
}

bool URafMegastructureSocketType::AllowsFace(ERafGridFace Face) const
{
	return RafMegastructureGrid::IsWallFace(Face) ? bOnWalls : bOnFloorsAndCeilings;
}

bool RafMegastructureGrid::IsWallFace(ERafGridFace Face)
{
	return Face != ERafGridFace::Up && Face != ERafGridFace::Down;
}

ERafGridFace RafMegastructureGrid::GetOppositeFace(ERafGridFace Face)
{
	switch (Face)
	{
	case ERafGridFace::PosX: return ERafGridFace::NegX;
	case ERafGridFace::NegX: return ERafGridFace::PosX;
	case ERafGridFace::PosY: return ERafGridFace::NegY;
	case ERafGridFace::NegY: return ERafGridFace::PosY;
	case ERafGridFace::Up: return ERafGridFace::Down;
	default: return ERafGridFace::Up;
	}
}

FIntVector RafMegastructureGrid::GetFaceOffset(ERafGridFace Face)
{
	switch (Face)
	{
	case ERafGridFace::PosX: return FIntVector(1, 0, 0);
	case ERafGridFace::NegX: return FIntVector(-1, 0, 0);
	case ERafGridFace::PosY: return FIntVector(0, 1, 0);
	case ERafGridFace::NegY: return FIntVector(0, -1, 0);
	case ERafGridFace::Up: return FIntVector(0, 0, 1);
	default: return FIntVector(0, 0, -1);
	}
}

bool RafMegastructureGrid::IsPositiveFace(ERafGridFace Face)
{
	return Face == ERafGridFace::PosX || Face == ERafGridFace::PosY || Face == ERafGridFace::Up;
}

FIntVector RafMegastructureGrid::GetFaceKey(const FIntVector& Cell, ERafGridFace Face)
{
	// the face's center in half cells, which the cells on both sides share
	return Cell * 2 + GetFaceOffset(Face);
}

ERafGridFace RafMegastructureGrid::TurnFace(ERafGridFace Face, int32 Turns)
{
	if (!IsWallFace(Face))
	{
		return Face;
	}

	return WallOrder[(GetWallTurns(Face) + Turns) & 3];
}

FIntVector RafMegastructureGrid::TurnCell(const FIntVector& Cell, int32 Turns)
{
	switch (Turns & 3)
	{
	case 1: return FIntVector(-Cell.Y, Cell.X, Cell.Z);
	case 2: return FIntVector(-Cell.X, -Cell.Y, Cell.Z);
	case 3: return FIntVector(Cell.Y, -Cell.X, Cell.Z);
	default: return Cell;
	}
}

FTransform RafMegastructureGrid::MakeTransform(const FIntVector& Cell, int32 Turns)
{
	return FTransform(FRotator(0.0, (Turns & 3) * 90.0, 0.0), FVector(Cell) * CellSize);
}

FRafMegastructureSocket RafMegastructureGrid::PlaceSocket(const FRafMegastructureSocket& Socket, const FIntVector& Cell, int32 Turns)
{
	FRafMegastructureSocket Placed = Socket;
	Placed.Cell = Cell + TurnCell(Socket.Cell, Turns);
	Placed.Face = TurnFace(Socket.Face, Turns);
	Placed.Side = TurnFace(Socket.Side, Turns);
	return Placed;
}

bool RafMegastructureGrid::Meet(const FRafMegastructureSocket& A, const FRafMegastructureSocket& B)
{
	return B.Cell == A.Cell + GetFaceOffset(A.Face) && B.Face == GetOppositeFace(A.Face);
}

FVector RafMegastructureGrid::GetCellCenter(const FIntVector& Cell)
{
	// a cell reaches from FloorHeight under its floor to the next cell's, so its center is over its floor
	return FVector(Cell * CellSize + FIntVector(0, 0, CellSize / 2 - FloorHeight));
}

FVector RafMegastructureGrid::GetFaceCenter(const FIntVector& Cell, ERafGridFace Face)
{
	return GetCellCenter(Cell) + FVector(GetFaceOffset(Face) * (CellSize / 2));
}

FTransform RafMegastructureGrid::MakeFaceTransform(const FIntVector& Cell, ERafGridFace Face, ERafGridFace Side)
{
	// nothing tilts: on a floor or ceiling, up stays up
	const ERafGridFace Forward = IsWallFace(Face) ? Face : Side;
	return FTransform(FRotator(0.0, GetWallTurns(Forward) * 90.0, 0.0), GetFaceCenter(Cell, Face));
}

bool RafMegastructureGrid::Connect(const FRafMegastructureSocket& A, const FRafMegastructureSocket& B, const ARafMegastructureInsert* Insert)
{
	if (!Meet(A, B) || !A.Type || !B.Type)
	{
		return false;
	}
	if (A.Type == B.Type)
	{
		return !A.Type->bHasSide || A.Side == B.Side;
	}
	return Insert && Insert->IsAdapter() && Insert->Fits(A.Type, B.Type);
}
