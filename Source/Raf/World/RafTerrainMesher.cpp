#include "RafTerrainMesher.h"
#include "RafTerrainField.h"
#include "Algo/Sort.h"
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

		/** Columns a painted triangle mixes */
		constexpr int32 PaintSlots = FRafBiomeField::MaxPaintWeights;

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

		/** Adds Weight to Column's entry among Candidates, adding the entry when there isn't one */
		void AddCandidate(FRafBiomeWeights& Candidates, int32 Column, float Weight)
		{
			for (FRafBiomeWeight& Entry : Candidates)
			{
				if (Entry.Index == Column)
				{
					Entry.Weight += Weight;
					return;
				}
			}
			Candidates.Add({ Column, Weight });
		}

		/** The paint one vertex has for one set of columns: its elements in UV1, UV2 and the colors */
		struct FCornerPaint
		{
			int32 Columns[PaintSlots];
			int32 FirstColumnsElement = INDEX_NONE;
			int32 LastColumnsElement = INDEX_NONE;
			int32 WeightsElement = INDEX_NONE;
			/** Next paint of the same vertex, or INDEX_NONE */
			int32 Next = INDEX_NONE;
		};
	}

	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, FIntPoint Chunk, int32 ChunkSize, int32 CellSize)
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

		if (Biomes)
		{
			Result->PaintHash = PaintChunk(Field, *Biomes, View, Origin, ChunkSize, CellSize, Mesh);
		}

		Result->BuildSeconds = FPlatformTime::Seconds() - StartTime;
		return Result;
	}

	uint32 PaintChunk(const FRafTerrainField& Field, const FRafBiomeField& Biomes, ERafBiomeView View, const FVector& Origin, int32 ChunkSize, int32 CellSize, FDynamicMesh3& Mesh)
	{
		if (Mesh.TriangleCount() == 0 || !Mesh.HasAttributes() || !Mesh.Attributes()->PrimaryNormals())
		{
			return 0;
		}

		const double Cell = CellSize;
		const int32 Samples = ChunkSize / CellSize + 1;
		const int32 ShapeCells = Biomes.GetGroundShapeCells(CellSize);
		const int32 GridSize = Samples + 2 * ShapeCells;

		// Ground heights on the cell grid, reaching ShapeCells past the chunk so the ground shape can be measured at its
		// edges. A vertex on a face shared with another chunk blends the same corners in both, so the paint matches
		// across it. FRafBiomeField::MakePoint uses the same corners and formulas for gameplay's queries.
		TArray<double> Heights;
		Heights.SetNumUninitialized(GridSize * GridSize);
		for (int32 Y = 0; Y < GridSize; ++Y)
		{
			for (int32 X = 0; X < GridSize; ++X)
			{
				Heights[X + Y * GridSize] = Field.GetGroundHeight(Origin.X + (X - ShapeCells) * Cell, Origin.Y + (Y - ShapeCells) * Cell);
			}
		}
		const auto HeightAt = [&Heights, GridSize, ShapeCells](int32 X, int32 Y)
		{
			return Heights[(X + ShapeCells) + (Y + ShapeCells) * GridSize];
		};

		TArray<double> Shapes;
		Shapes.SetNumUninitialized(Samples * Samples);
		for (int32 Y = 0; Y < Samples; ++Y)
		{
			for (int32 X = 0; X < Samples; ++X)
			{
				Shapes[X + Y * Samples] = FRafBiomeField::GetGroundShape(HeightAt(X, Y),
					HeightAt(X - ShapeCells, Y), HeightAt(X + ShapeCells, Y), HeightAt(X, Y - ShapeCells), HeightAt(X, Y + ShapeCells));
			}
		}
		const auto ShapeAt = [&Shapes, Samples](int32 X, int32 Y)
		{
			return Shapes[X + Y * Samples];
		};

		// each vertex's normal, from whichever corner of a triangle names it
		const FDynamicMeshNormalOverlay* const Normals = Mesh.Attributes()->PrimaryNormals();
		TArray<FVector3f> VertexNormals;
		VertexNormals.Init(FVector3f::UpVector, Mesh.MaxVertexID());
		for (const int32 TriangleID : Mesh.TriangleIndicesItr())
		{
			const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
			const FIndex3i Elements = Normals->GetTriangle(TriangleID);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				if (Elements[Corner] >= 0)
				{
					VertexNormals[Triangle[Corner]] = Normals->GetElement(Elements[Corner]);
				}
			}
		}

		// what View paints at each vertex: up to PaintSlots columns of the surface table, strongest first
		TArray<FRafBiomeWeight> VertexWeights;
		VertexWeights.SetNum(Mesh.MaxVertexID() * PaintSlots);
		FRafBiomeWeights Weights;
		FRafBiomePoint Point;
		for (const int32 VertexID : Mesh.VertexIndicesItr())
		{
			const FVector3d Local = Mesh.GetVertex(VertexID);
			const double CellX = FMath::Clamp(FMath::FloorToDouble(Local.X / Cell), 0.0, Samples - 2.0);
			const double CellY = FMath::Clamp(FMath::FloorToDouble(Local.Y / Cell), 0.0, Samples - 2.0);
			const int32 X0 = static_cast<int32>(CellX);
			const int32 Y0 = static_cast<int32>(CellY);
			const double Tx = Local.X / Cell - CellX;
			const double Ty = Local.Y / Cell - CellY;

			Point.Position = Origin + Local;
			Point.Normal = VertexNormals[VertexID];
			Point.GroundHeight = FRafBiomeField::Bilinear(HeightAt(X0, Y0), HeightAt(X0 + 1, Y0), HeightAt(X0, Y0 + 1), HeightAt(X0 + 1, Y0 + 1), Tx, Ty);
			Point.GroundShape = FRafBiomeField::Bilinear(ShapeAt(X0, Y0), ShapeAt(X0 + 1, Y0), ShapeAt(X0, Y0 + 1), ShapeAt(X0 + 1, Y0 + 1), Tx, Ty);

			Biomes.GetPaintWeights(Point, View, Weights);
			for (int32 Slot = 0; Slot < Weights.Num() && Slot < PaintSlots; ++Slot)
			{
				VertexWeights[VertexID * PaintSlots + Slot] = Weights[Slot];
			}
		}

		// Columns 0 and 1 go to UV1, 2 and 3 to UV2, and their weights to the vertex colors. Any earlier paint is replaced.
		FDynamicMeshAttributeSet* const Attributes = Mesh.Attributes();
		Attributes->SetNumUVLayers(FMath::Max(Attributes->NumUVLayers(), 3));
		Attributes->EnablePrimaryColors();
		FDynamicMeshUVOverlay* const FirstColumns = Attributes->GetUVLayer(1);
		FDynamicMeshUVOverlay* const LastColumns = Attributes->GetUVLayer(2);
		FDynamicMeshColorOverlay* const ColumnWeights = Attributes->PrimaryColors();
		FirstColumns->ClearElements();
		LastColumns->ClearElements();
		ColumnWeights->ClearElements();

		// a vertex shares its elements between the triangles that mix the same columns, so the overlays stay small
		TArray<FCornerPaint> Paints;
		TArray<int32> FirstPaint;
		FirstPaint.Init(INDEX_NONE, Mesh.MaxVertexID());

		uint32 Hash = FCrc::MemCrc32(&View, sizeof(View));
		FRafBiomeWeights Candidates;
		for (const int32 TriangleID : Mesh.TriangleIndicesItr())
		{
			const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);

			// the strongest columns over the three corners, so all three blend the same ones and interpolate cleanly
			Candidates.Reset();
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				for (int32 Slot = 0; Slot < PaintSlots; ++Slot)
				{
					const FRafBiomeWeight& Entry = VertexWeights[Triangle[Corner] * PaintSlots + Slot];
					if (Entry.Index != INDEX_NONE && Entry.Weight > 0.0f)
					{
						AddCandidate(Candidates, Entry.Index, Entry.Weight);
					}
				}
			}
			Candidates.Sort([](const FRafBiomeWeight& A, const FRafBiomeWeight& B)
			{
				return A.Weight != B.Weight ? A.Weight > B.Weight : A.Index < B.Index;
			});

			int32 Columns[PaintSlots];
			const int32 UsedSlots = FMath::Min(Candidates.Num(), PaintSlots);
			for (int32 Slot = 0; Slot < PaintSlots; ++Slot)
			{
				Columns[Slot] = Slot < UsedSlots ? Candidates[Slot].Index : FRafBiomeField::MissingColumn;
			}
			// in column order, so neighbouring triangles that mix the same columns share their vertices' elements
			Algo::Sort(MakeArrayView(Columns, UsedSlots));
			const int32 StrongestColumn = UsedSlots > 0 ? Candidates[0].Index : FRafBiomeField::MissingColumn;

			FIndex3i FirstElements;
			FIndex3i LastElements;
			FIndex3i WeightElements;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const int32 VertexID = Triangle[Corner];
				int32 PaintIndex = FirstPaint[VertexID];
				while (PaintIndex != INDEX_NONE && FMemory::Memcmp(Paints[PaintIndex].Columns, Columns, sizeof(Columns)) != 0)
				{
					PaintIndex = Paints[PaintIndex].Next;
				}

				if (PaintIndex == INDEX_NONE)
				{
					// this corner's own weights for the triangle's columns; slots past UsedSlots stay empty
					float CornerWeights[PaintSlots] = {};
					float Total = 0.0f;
					for (int32 Slot = 0; Slot < UsedSlots; ++Slot)
					{
						for (int32 Entry = 0; Entry < PaintSlots; ++Entry)
						{
							const FRafBiomeWeight& Weight = VertexWeights[VertexID * PaintSlots + Entry];
							if (Weight.Index == Columns[Slot])
							{
								CornerWeights[Slot] = Weight.Weight;
								Total += Weight.Weight;
								break;
							}
						}
					}
					if (Total <= 0.0f)
					{
						// none of its own columns made it into the triangle, so it takes the strongest
						for (int32 Slot = 0; Slot < UsedSlots; ++Slot)
						{
							if (Columns[Slot] == StrongestColumn)
							{
								CornerWeights[Slot] = 1.0f;
							}
						}
						Total = 1.0f;
					}

					PaintIndex = Paints.Num();
					FCornerPaint& Paint = Paints.AddDefaulted_GetRef();
					FMemory::Memcpy(Paint.Columns, Columns, sizeof(Columns));
					Paint.FirstColumnsElement = FirstColumns->AppendElement(FVector2f(static_cast<float>(Columns[0]), static_cast<float>(Columns[1])));
					Paint.LastColumnsElement = LastColumns->AppendElement(FVector2f(static_cast<float>(Columns[2]), static_cast<float>(Columns[3])));
					Paint.WeightsElement = ColumnWeights->AppendElement(FVector4f(CornerWeights[0] / Total, CornerWeights[1] / Total, CornerWeights[2] / Total, CornerWeights[3] / Total));
					Paint.Next = FirstPaint[VertexID];
					FirstPaint[VertexID] = PaintIndex;
				}

				const FCornerPaint& Paint = Paints[PaintIndex];
				FirstElements[Corner] = Paint.FirstColumnsElement;
				LastElements[Corner] = Paint.LastColumnsElement;
				WeightElements[Corner] = Paint.WeightsElement;

				// what the GPU gets: the columns and the weights as 8-bit colors
				const FVector4f CornerWeights = ColumnWeights->GetElement(Paint.WeightsElement);
				const uint8 Quantized[PaintSlots] = {
					static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(CornerWeights.X, 0.0f, 1.0f) * 255.0f)),
					static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(CornerWeights.Y, 0.0f, 1.0f) * 255.0f)),
					static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(CornerWeights.Z, 0.0f, 1.0f) * 255.0f)),
					static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(CornerWeights.W, 0.0f, 1.0f) * 255.0f))
				};
				Hash = FCrc::MemCrc32(Quantized, sizeof(Quantized), Hash);
			}

			FirstColumns->SetTriangle(TriangleID, FirstElements);
			LastColumns->SetTriangle(TriangleID, LastElements);
			ColumnWeights->SetTriangle(TriangleID, WeightElements);
			Hash = FCrc::MemCrc32(Columns, sizeof(Columns), Hash);
		}

		return Hash;
	}
}
