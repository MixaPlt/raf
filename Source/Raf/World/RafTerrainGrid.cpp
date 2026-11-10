#include "RafTerrainGrid.h"
#include "RafTerrainField.h"

FRafTerrainGrid::FRafTerrainGrid(int32 InChunkSize, int32 InCellSize, bool bInFlatShading)
	: CellSize(FMath::Max(InCellSize, 1))
	, bFlatShading(bInFlatShading)
{
	ChunkSize = FMath::Max(InChunkSize / CellSize, 1) * CellSize;
}

FIntVector FRafTerrainGrid::GetChunkAt(const FVector& Location, ERafTerrainLod Lod) const
{
	const double Size = GetChunkWidth(Lod);
	return FIntVector(FMath::FloorToInt32(Location.X / Size), FMath::FloorToInt32(Location.Y / Size), FMath::FloorToInt32(Location.Z / Size));
}

FVector FRafTerrainGrid::GetChunkOrigin(const FIntVector& Key, ERafTerrainLod Lod) const
{
	const double Size = GetChunkWidth(Lod);
	return FVector(Key.X * Size, Key.Y * Size, Key.Z * Size);
}

double FRafTerrainGrid::GetDistanceToChunk(const FVector& Location, const FIntVector& Key, ERafTerrainLod Lod) const
{
	const FVector Min = GetChunkOrigin(Key, Lod);
	return FMath::Sqrt(FBox(Min, Min + FVector(GetChunkWidth(Lod))).ComputeSquaredDistanceToPoint(Location));
}

FRafTerrainChunkLayout FRafTerrainGrid::GetLayout(ERafTerrainLod Lod) const
{
	const int32 Scale = GetScale(Lod);
	FRafTerrainChunkLayout Layout;
	Layout.ChunkSize = ChunkSize * Scale;
	Layout.CellSize = CellSize * Scale;
	Layout.CaveStep = FMath::RoundToInt32(FRafTerrainField::CaveGridStep) * Scale;
	// far chunks are painted as finely as near ones, so the biomes' surface patterns keep their scale
	Layout.PaintCellSize = CellSize;
	// one of its own cells: about the most a far chunk's surface strays from a near chunk's along the face they share
	Layout.SkirtLength = Lod == ERafTerrainLod::Far ? Layout.CellSize : 0;
	Layout.bFlatShading = bFlatShading;
	return Layout;
}

FIntVector FRafTerrainGrid::GetBlockOf(const FIntVector& NearChunk)
{
	// rounding down, also below zero
	const auto Divide = [](int32 Value) { return Value >= 0 ? Value / FarScale : -((FarScale - 1 - Value) / FarScale); };
	return FIntVector(Divide(NearChunk.X), Divide(NearChunk.Y), Divide(NearChunk.Z));
}

FRafNearChunksOfBlock FRafTerrainGrid::GetNearChunksOf(const FIntVector& Block)
{
	FRafNearChunksOfBlock NearChunks;
	for (int32 Z = 0; Z < FarScale; ++Z)
	{
		for (int32 Y = 0; Y < FarScale; ++Y)
		{
			for (int32 X = 0; X < FarScale; ++X)
			{
				NearChunks.Add(FIntVector(Block.X * FarScale + X, Block.Y * FarScale + Y, Block.Z * FarScale + Z));
			}
		}
	}
	return NearChunks;
}
