#include "RafMegastructureGrid.h"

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

ERafGridFace RafMegastructureGrid::TurnFace(ERafGridFace Face, int32 Turns)
{
	if (!IsWallFace(Face))
	{
		return Face;
	}

	// the wall faces in the order a quarter turn of yaw takes them
	static constexpr ERafGridFace Order[4] = { ERafGridFace::PosX, ERafGridFace::PosY, ERafGridFace::NegX, ERafGridFace::NegY };
	int32 Index = 0;
	while (Order[Index] != Face)
	{
		++Index;
	}
	return Order[(Index + Turns) & 3];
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

bool RafMegastructureGrid::Connect(const FRafMegastructureSocket& A, const FRafMegastructureSocket& B)
{
	return Meet(A, B) && A.Type && A.Type == B.Type && (!A.Type->bHasSide || A.Side == B.Side);
}
