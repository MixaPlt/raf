#include "RafTerrainMesher.h"
#include "RafTerrainField.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Generators/MarchingCubes.h"
#include "HAL/PlatformTime.h"
#include "Misc/Crc.h"

namespace RafTerrainMesher
{
	// inside this namespace only, so it can't reach other files when the module builds them together (unity build)
	using namespace UE::Geometry;

	namespace
	{
		/** Offset of the finite differences that give vertex normals */
		constexpr double NormalSampleOffset = 10.0;

		/** Half-height of the box used to gather cave segments at every height of a footprint */
		constexpr double HugeHeight = 1.0e12;

		/** UVs per centimeter: one UV unit per meter. Chunk sizes are whole meters, so tiling textures continue across chunks. */
		constexpr double UVScale = 1.0 / 100.0;

		/** Returns the surface normal at Position: the direction in which the density falls fastest, toward the air */
		FVector3f ComputeNormal(const FRafTerrainField& Field, const FVector& Position, TConstArrayView<FRafCaveSegment> Segments)
		{
			const auto DensityAt = [&Field, Segments](const FVector& Sample)
			{
				return Field.GetDensity(Sample, Field.GetGroundHeight(Sample.X, Sample.Y), Segments);
			};

			// sampling the field itself, not the chunk's grid, gives a vertex on a shared face the same normal in both chunks
			const double GroundHere = Field.GetGroundHeight(Position.X, Position.Y);
			const FVector Up(0.0, 0.0, NormalSampleOffset);
			const double GradientX = DensityAt(Position + FVector(NormalSampleOffset, 0.0, 0.0)) - DensityAt(Position - FVector(NormalSampleOffset, 0.0, 0.0));
			const double GradientY = DensityAt(Position + FVector(0.0, NormalSampleOffset, 0.0)) - DensityAt(Position - FVector(0.0, NormalSampleOffset, 0.0));
			const double GradientZ = Field.GetDensity(Position + Up, GroundHere, Segments) - Field.GetDensity(Position - Up, GroundHere, Segments);

			FVector Normal(-GradientX, -GradientY, -GradientZ);
			if (!Normal.Normalize())
			{
				return FVector3f::UpVector;
			}
			return FVector3f(Normal);
		}

		/** Adds Position, rounded to a tenth of a millimeter, to a running hash */
		uint32 HashPosition(const FVector3d& Position, uint32 Hash)
		{
			const int64 Rounded[3] = {
				static_cast<int64>(FMath::RoundToDouble(Position.X * 100.0)),
				static_cast<int64>(FMath::RoundToDouble(Position.Y * 100.0)),
				static_cast<int64>(FMath::RoundToDouble(Position.Z * 100.0))
			};
			return FCrc::MemCrc32(Rounded, sizeof(Rounded), Hash);
		}
	}

	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, FIntPoint Chunk, int32 ChunkSize, int32 CellSize)
	{
		const double StartTime = FPlatformTime::Seconds();

		TSharedRef<FRafTerrainChunkMesh> Result = MakeShared<FRafTerrainChunkMesh>();
		Result->Chunk = Chunk;

		const double Size = ChunkSize;
		const double Cell = CellSize;
		const int32 Samples = ChunkSize / CellSize + 1;
		const FVector Origin(Chunk.X * Size, Chunk.Y * Size, 0.0);
		Result->Origin = Origin;

		// ground heights at every cell corner of the footprint, including the edges it shares with its neighbours
		TArray<double> GroundHeights;
		GroundHeights.SetNumUninitialized(Samples * Samples);
		double MinGround = TNumericLimits<double>::Max();
		double MaxGround = TNumericLimits<double>::Lowest();
		for (int32 Y = 0; Y < Samples; ++Y)
		{
			for (int32 X = 0; X < Samples; ++X)
			{
				const double Height = Field.GetGroundHeight(Origin.X + X * Cell, Origin.Y + Y * Cell);
				GroundHeights[X + Y * Samples] = Height;
				MinGround = FMath::Min(MinGround, Height);
				MaxGround = FMath::Max(MaxGround, Height);
			}
		}

		// every cave segment that can reach the footprint, at any height
		TArray<FRafCaveSegment> Segments;
		Field.GatherCaveSegments(FBox(FVector(Origin.X, Origin.Y, -HugeHeight), FVector(Origin.X + Size, Origin.Y + Size, HugeHeight)), Segments);

		// The surface lies within the ground's height range or along a tunnel wall, so every other cube is all air or all
		// rock. Tunnels carve nothing above the ground, so their boxes stop there.
		const double SurfaceTop = MaxGround + Cell;
		const double GroundBottom = MinGround - Cell;
		const double TunnelMargin = Field.GetSettings().CaveEdgeRounding + Cell;
		TArray<FBox> TunnelBoxes;
		double SurfaceBottom = GroundBottom;
		for (const FRafCaveSegment& Segment : Segments)
		{
			const double Grow = FMath::Max(Segment.StartRadius, Segment.EndRadius) + TunnelMargin;
			FBox TunnelBox = FBox(Segment.Start.ComponentMin(Segment.End), Segment.Start.ComponentMax(Segment.End)).ExpandBy(Grow);
			TunnelBox.Max.Z = FMath::Min(TunnelBox.Max.Z, SurfaceTop);
			if (TunnelBox.Max.Z > TunnelBox.Min.Z)
			{
				TunnelBoxes.Add(TunnelBox);
				SurfaceBottom = FMath::Min(SurfaceBottom, TunnelBox.Min.Z);
			}
		}

		FDynamicMesh3& Mesh = Result->Mesh;
		TArray<FRafCaveSegment> CubeSegments;
		const int64 LowestCube = FMath::FloorToInt64(SurfaceBottom / Size);
		const int64 HighestCube = FMath::FloorToInt64(SurfaceTop / Size);

		for (int64 Cube = LowestCube; Cube <= HighestCube; ++Cube)
		{
			const double Bottom = static_cast<double>(Cube) * Size;
			const FBox CubeBox(FVector(Origin.X, Origin.Y, Bottom), FVector(Origin.X + Size, Origin.Y + Size, Bottom + Size));

			bool bHasSurface = Bottom <= SurfaceTop && Bottom + Size >= GroundBottom;
			for (int32 Index = 0; !bHasSurface && Index < TunnelBoxes.Num(); ++Index)
			{
				bHasSurface = TunnelBoxes[Index].Intersect(CubeBox);
			}
			if (!bHasSurface)
			{
				continue;
			}

			CubeSegments.Reset();
			for (const FRafCaveSegment& Segment : Segments)
			{
				if (Segment.Bounds.Intersect(CubeBox))
				{
					CubeSegments.Add(Segment);
				}
			}

			FMarchingCubes MarchingCubes;
			// marching cubes makes (width / cube size) + 1 cells along each axis, so stopping one cell short covers exactly the cube
			MarchingCubes.Bounds = FAxisAlignedBox3d(
				FVector3d(Origin.X, Origin.Y, Bottom),
				FVector3d(Origin.X + Size - Cell, Origin.Y + Size - Cell, Bottom + Size - Cell));
			MarchingCubes.CubeSize = Cell;
			MarchingCubes.IsoValue = 0.0;
			MarchingCubes.RootMode = ERootfindingModes::SingleLerp;
			// the whole chunk is already one worker task, and one thread keeps the output order the same on every machine
			MarchingCubes.bParallelCompute = false;
			MarchingCubes.Implicit = [&Field, &GroundHeights, &CubeSegments, Origin, Cell, Samples](FVector3d Position) -> double
			{
				// corners lie exactly on the footprint's sample grid, where the ground height is already known
				const int32 X = FMath::RoundToInt32((Position.X - Origin.X) / Cell);
				const int32 Y = FMath::RoundToInt32((Position.Y - Origin.Y) / Cell);
				const bool bOnGrid = X >= 0 && X < Samples && Y >= 0 && Y < Samples
					&& Position.X == Origin.X + Cell * X && Position.Y == Origin.Y + Cell * Y;
				const double Ground = bOnGrid ? GroundHeights[X + Y * Samples] : Field.GetGroundHeight(Position.X, Position.Y);
				return Field.GetDensity(Position, Ground, CubeSegments);
			};
			MarchingCubes.Generate();
			++Result->CubeCount;

			// Each cube keeps its own vertices. The ones on a face shared with another cube or chunk sit at identical
			// positions, so no crack shows.
			const int32 FirstVertex = Mesh.MaxVertexID();
			for (const FVector3d& Vertex : MarchingCubes.Vertices)
			{
				Mesh.AppendVertex(Vertex - Origin);
			}
			for (const FIndex3i& Triangle : MarchingCubes.Triangles)
			{
				if (Mesh.AppendTriangle(Triangle.A + FirstVertex, Triangle.B + FirstVertex, Triangle.C + FirstVertex) < 0)
				{
					++Result->RejectedTriangleCount;
				}
			}
		}

		if (Mesh.TriangleCount() > 0)
		{
			Mesh.EnableAttributes();
			FDynamicMeshNormalOverlay* const Normals = Mesh.Attributes()->PrimaryNormals();
			FDynamicMeshUVOverlay* const UVs = Mesh.Attributes()->PrimaryUV();

			// nothing was removed from the mesh, so vertex IDs are dense and each vertex's element ID equals its vertex ID
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				const FVector3d Local = Mesh.GetVertex(VertexID);
				Normals->AppendElement(ComputeNormal(Field, Origin + Local, Segments));
				UVs->AppendElement(FVector2f(static_cast<float>(Local.X * UVScale), static_cast<float>(Local.Y * UVScale)));
			}
			for (const int32 TriangleID : Mesh.TriangleIndicesItr())
			{
				const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
				Normals->SetTriangle(TriangleID, Triangle);
				UVs->SetTriangle(TriangleID, Triangle);
			}
		}

		uint32 Hash = FCrc::MemCrc32(&Chunk, sizeof(Chunk));
		for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
		{
			Hash = HashPosition(Mesh.GetVertex(VertexID), Hash);
		}
		for (const int32 TriangleID : Mesh.TriangleIndicesItr())
		{
			const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
			Hash = FCrc::MemCrc32(&Triangle, sizeof(Triangle), Hash);
		}
		Result->Hash = Hash;

		Result->BuildSeconds = FPlatformTime::Seconds() - StartTime;
		return Result;
	}
}
