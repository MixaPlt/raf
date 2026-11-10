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

		/** UVs per centimeter: one UV unit per meter. Chunk sizes are whole meters, so tiling textures continue across chunks. */
		constexpr double UVScale = 1.0 / 100.0;

		/** Columns a painted triangle mixes */
		constexpr int32 PaintSlots = FRafBiomeField::MaxPaintWeights;

		/**
		 *  Cave distances (FRafTerrainField::GetCaveDistance) on a grid around a chunk, blended between its points. The
		 *  grid is aligned to the world, not the chunk, so neighbouring chunks with the same step blend the same points
		 *  along their shared faces and their surfaces meet.
		 */
		struct FCaveGrid
		{
			double Step = FRafTerrainField::CaveGridStep;
			int64 FirstX = 0;
			int64 FirstY = 0;
			int64 FirstZ = 0;
			int32 CountX = 0;
			int32 CountY = 0;
			int32 CountZ = 0;
			TArray<float> Distances;

			/** Samples the caves at every point of a grid of InStep from Min to Max */
			void Build(const FRafTerrainField& Field, const FVector& Min, const FVector& Max, double InStep)
			{
				Step = InStep;
				FirstX = FMath::FloorToInt64(Min.X / Step);
				FirstY = FMath::FloorToInt64(Min.Y / Step);
				FirstZ = FMath::FloorToInt64(Min.Z / Step);
				CountX = static_cast<int32>(FMath::CeilToInt64(Max.X / Step) - FirstX) + 1;
				CountY = static_cast<int32>(FMath::CeilToInt64(Max.Y / Step) - FirstY) + 1;
				CountZ = static_cast<int32>(FMath::CeilToInt64(Max.Z / Step) - FirstZ) + 1;
				Distances.SetNumUninitialized(CountX * CountY * CountZ);

				// every grid point looks at the same few Voronoi cells, so their points are found once
				FRafTerrainField::FCaveCells Cells;
				Field.GatherCaveCells(
					FVector(static_cast<double>(FirstX), static_cast<double>(FirstY), static_cast<double>(FirstZ)) * Step,
					FVector(static_cast<double>(FirstX + CountX - 1), static_cast<double>(FirstY + CountY - 1), static_cast<double>(FirstZ + CountZ - 1)) * Step,
					Cells);

				for (int32 Y = 0; Y < CountY; ++Y)
				{
					for (int32 X = 0; X < CountX; ++X)
					{
						const double WorldX = static_cast<double>(FirstX + X) * Step;
						const double WorldY = static_cast<double>(FirstY + Y) * Step;
						const double Ground = Field.GetGroundHeight(WorldX, WorldY);
						for (int32 Z = 0; Z < CountZ; ++Z)
						{
							const double WorldZ = static_cast<double>(FirstZ + Z) * Step;
							Distances[GetIndex(X, Y, Z)] = static_cast<float>(Field.GetCaveDistance(FVector(WorldX, WorldY, WorldZ), Ground, &Cells));
						}
					}
				}
			}

			int32 GetIndex(int32 X, int32 Y, int32 Z) const
			{
				return X + CountX * (Y + CountY * Z);
			}

			/** Returns the cave distance at Position, blended from the eight grid points around it */
			double Sample(const FVector& Position) const
			{
				const double GridX = Position.X / Step - static_cast<double>(FirstX);
				const double GridY = Position.Y / Step - static_cast<double>(FirstY);
				const double GridZ = Position.Z / Step - static_cast<double>(FirstZ);
				const int32 X = FMath::Clamp(FMath::FloorToInt32(GridX), 0, CountX - 2);
				const int32 Y = FMath::Clamp(FMath::FloorToInt32(GridY), 0, CountY - 2);
				const int32 Z = FMath::Clamp(FMath::FloorToInt32(GridZ), 0, CountZ - 2);
				const double Tx = FMath::Clamp(GridX - X, 0.0, 1.0);
				const double Ty = FMath::Clamp(GridY - Y, 0.0, 1.0);
				const double Tz = FMath::Clamp(GridZ - Z, 0.0, 1.0);

				// written so a grid point gives back exactly its own value
				const auto At = [this](int32 PointX, int32 PointY, int32 PointZ) { return static_cast<double>(Distances[GetIndex(PointX, PointY, PointZ)]); };
				const auto AlongX = [&](int32 PointY, int32 PointZ) { return (1.0 - Tx) * At(X, PointY, PointZ) + Tx * At(X + 1, PointY, PointZ); };
				const double Low = (1.0 - Ty) * AlongX(Y, Z) + Ty * AlongX(Y + 1, Z);
				const double High = (1.0 - Ty) * AlongX(Y, Z + 1) + Ty * AlongX(Y + 1, Z + 1);
				return (1.0 - Tz) * Low + Tz * High;
			}

			/** Returns the lowest cave distance among the grid points in and just around the box from Min to Max */
			double GetMinimum(const FVector& Min, const FVector& Max) const
			{
				const int32 X0 = FMath::Clamp(static_cast<int32>(FMath::FloorToInt64(Min.X / Step) - FirstX), 0, CountX - 1);
				const int32 Y0 = FMath::Clamp(static_cast<int32>(FMath::FloorToInt64(Min.Y / Step) - FirstY), 0, CountY - 1);
				const int32 Z0 = FMath::Clamp(static_cast<int32>(FMath::FloorToInt64(Min.Z / Step) - FirstZ), 0, CountZ - 1);
				const int32 X1 = FMath::Clamp(static_cast<int32>(FMath::CeilToInt64(Max.X / Step) - FirstX), 0, CountX - 1);
				const int32 Y1 = FMath::Clamp(static_cast<int32>(FMath::CeilToInt64(Max.Y / Step) - FirstY), 0, CountY - 1);
				const int32 Z1 = FMath::Clamp(static_cast<int32>(FMath::CeilToInt64(Max.Z / Step) - FirstZ), 0, CountZ - 1);

				double Lowest = FRafTerrainField::FarFromCaves;
				for (int32 Z = Z0; Z <= Z1; ++Z)
				{
					for (int32 Y = Y0; Y <= Y1; ++Y)
					{
						for (int32 X = X0; X <= X1; ++X)
						{
							Lowest = FMath::Min(Lowest, static_cast<double>(Distances[GetIndex(X, Y, Z)]));
						}
					}
				}
				return Lowest;
			}
		};

		/** Returns the surface normal at Position: the direction in which the density falls fastest, toward the air */
		FVector3f ComputeNormal(const FRafTerrainField& Field, const FVector& Position, TFunctionRef<double(const FVector&)> CaveDistanceAt)
		{
			const auto DensityAt = [&Field, &CaveDistanceAt](const FVector& Sample)
			{
				return Field.GetDensity(Sample, Field.GetGroundHeight(Sample.X, Sample.Y), CaveDistanceAt(Sample));
			};

			// sampling the field and the world-aligned cave grid, not the chunk's cells, gives a vertex on a shared face the
			// same normal in both chunks
			const double GroundHere = Field.GetGroundHeight(Position.X, Position.Y);
			const FVector Up(0.0, 0.0, NormalSampleOffset);
			const double GradientX = DensityAt(Position + FVector(NormalSampleOffset, 0.0, 0.0)) - DensityAt(Position - FVector(NormalSampleOffset, 0.0, 0.0));
			const double GradientY = DensityAt(Position + FVector(0.0, NormalSampleOffset, 0.0)) - DensityAt(Position - FVector(0.0, NormalSampleOffset, 0.0));
			const double GradientZ = Field.GetDensity(Position + Up, GroundHere, CaveDistanceAt(Position + Up))
				- Field.GetDensity(Position - Up, GroundHere, CaveDistanceAt(Position - Up));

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

		/**
		 *  Returns whether physics keeps the triangle A B C when it cooks a chunk's collision. The corners are relative to
		 *  the chunk and in floats, which is how the component hands them over. These are the tests of
		 *  UDynamicMeshComponent::GetPhysicsTriMeshData and then Chaos::CleanTrimesh. Chaos takes the first two corners the
		 *  other way round, because it flips the winding, and in floats that can change the area it works out.
		 */
		bool IsCollidable(const FVector3f& A, const FVector3f& B, const FVector3f& C)
		{
			if (A == B || A == C || B == C)
			{
				return false;
			}
			return FVector3f::CrossProduct(A - B, A - C).SizeSquared() >= UE_SMALL_NUMBER
				&& FVector3f::CrossProduct(B - A, B - C).SizeSquared() > UE_SMALL_NUMBER;
		}

		/**
		 *  Splits every triangle of Mesh into four at its edges' midpoints, keeping the winding. Triangles that share an
		 *  edge share its midpoint, so the mesh stays as closed as it was, and its shape doesn't change.
		 */
		void SplitTriangles(FDynamicMesh3& Mesh)
		{
			FDynamicMesh3 Split;
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				Split.AppendVertex(Mesh.GetVertex(VertexID));
			}

			TMap<uint64, int32> Midpoints;
			const auto GetMidpoint = [&Mesh, &Split, &Midpoints](int32 A, int32 B)
			{
				const uint64 Key = (static_cast<uint64>(FMath::Min(A, B)) << 32) | static_cast<uint32>(FMath::Max(A, B));
				if (const int32* const Found = Midpoints.Find(Key))
				{
					return *Found;
				}
				const int32 Midpoint = Split.AppendVertex((Mesh.GetVertex(A) + Mesh.GetVertex(B)) * 0.5);
				Midpoints.Add(Key, Midpoint);
				return Midpoint;
			};

			for (const int32 TriangleID : Mesh.TriangleIndicesItr())
			{
				const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
				const int32 AB = GetMidpoint(Triangle.A, Triangle.B);
				const int32 BC = GetMidpoint(Triangle.B, Triangle.C);
				const int32 CA = GetMidpoint(Triangle.C, Triangle.A);
				Split.AppendTriangle(Triangle.A, AB, CA);
				Split.AppendTriangle(AB, Triangle.B, BC);
				Split.AppendTriangle(CA, BC, Triangle.C);
				Split.AppendTriangle(AB, BC, CA);
			}
			Mesh = MoveTemp(Split);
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

	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, const FRafBiomeField* Biomes, ERafBiomeView View, FIntVector Chunk, const FRafTerrainChunkLayout& Layout)
	{
		const double StartTime = FPlatformTime::Seconds();

		TSharedRef<FRafTerrainChunkMesh> Result = MakeShared<FRafTerrainChunkMesh>();
		Result->Chunk = Chunk;

		const double Size = Layout.ChunkSize;
		const double Cell = Layout.CellSize;
		const int32 Samples = Layout.ChunkSize / Layout.CellSize + 1;
		const FVector Origin(Chunk.X * Size, Chunk.Y * Size, Chunk.Z * Size);
		const FVector Top = Origin + FVector(Size);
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

		// Above the ground there's only water, whatever the caves do, and below it only rock, except where a cave comes
		// near enough to round into the rock. So a chunk holds a surface only where it reaches the ground or a cave, and
		// the rest are all water or all rock. Chunks above the ground are the most common and are done here.
		const bool bAboveGround = Origin.Z > MaxGround + Cell;
		bool bHasSurface = !bAboveGround && Top.Z >= MinGround - Cell;

		// cave distances on a grid over the chunk, a step beyond it so the normals' samples stay inside
		const bool bCaves = Field.GetSettings().bCaves && !bAboveGround;
		FCaveGrid Caves;
		if (bCaves)
		{
			const double Step = Layout.CaveStep;
			Caves.Build(Field, Origin - FVector(Step), Top + FVector(Step), Step);

			// blending never goes below the lowest grid point around it, so a chunk no cave comes near is all rock
			const double CaveNear = Field.GetSettings().CaveEdgeRounding + Step;
			bHasSurface = bHasSurface || Caves.GetMinimum(Origin, Top) <= CaveNear;
		}
		const auto CaveDistanceAt = [&Caves, bCaves](const FVector& Position)
		{
			return bCaves ? Caves.Sample(Position) : FRafTerrainField::FarFromCaves;
		};

		FDynamicMesh3& Mesh = Result->Mesh;
		if (bHasSurface)
		{
			FMarchingCubes MarchingCubes;
			// marching cubes makes (width / cube size) + 1 cells along each axis, so stopping one cell short covers exactly the chunk
			MarchingCubes.Bounds = FAxisAlignedBox3d(Origin, Top - FVector(Cell));
			MarchingCubes.CubeSize = Cell;
			MarchingCubes.IsoValue = 0.0;
			MarchingCubes.RootMode = ERootfindingModes::SingleLerp;
			// the whole chunk is already one worker task, and one thread keeps the output order the same on every machine
			MarchingCubes.bParallelCompute = false;
			MarchingCubes.Implicit = [&Field, &GroundHeights, &CaveDistanceAt, Origin, Cell, Samples](FVector3d Position) -> double
			{
				// corners lie exactly on the footprint's sample grid, where the ground height is already known
				const int32 X = FMath::RoundToInt32((Position.X - Origin.X) / Cell);
				const int32 Y = FMath::RoundToInt32((Position.Y - Origin.Y) / Cell);
				const bool bOnGrid = X >= 0 && X < Samples && Y >= 0 && Y < Samples
					&& Position.X == Origin.X + Cell * X && Position.Y == Origin.Y + Cell * Y;
				const double Ground = bOnGrid ? GroundHeights[X + Y * Samples] : Field.GetGroundHeight(Position.X, Position.Y);
				return Field.GetDensity(Position, Ground, CaveDistanceAt(Position));
			};
			MarchingCubes.Generate();

			// The vertices on a face shared with another chunk sit at identical positions in both, so no crack shows
			for (const FVector3d& Vertex : MarchingCubes.Vertices)
			{
				Mesh.AppendVertex(Vertex - Origin);
			}
			for (const FIndex3i& Triangle : MarchingCubes.Triangles)
			{
				// Where the surface only grazes a cell's corner, marching cubes leaves slivers with next to no area. Physics
				// drops them from the collision, and a chunk left with nothing to collide with logs a warning, so they're
				// dropped here as well. Too thin to see, they leave no hole in the drawn mesh either.
				if (!IsCollidable(FVector3f(Mesh.GetVertex(Triangle.A)), FVector3f(Mesh.GetVertex(Triangle.B)), FVector3f(Mesh.GetVertex(Triangle.C))))
				{
					continue;
				}
				if (Mesh.AppendTriangle(Triangle.A, Triangle.B, Triangle.C) < 0)
				{
					++Result->RejectedTriangleCount;
				}
			}
			if (Mesh.TriangleCount() == 0)
			{
				// slivers alone leave nothing to show or stand on, so the chunk is empty, like one of only water or only rock
				Mesh.Clear();
			}
		}

		// The paint lives on the vertices, so cells bigger than the paint's spacing would show the biomes' surface patterns
		// coarser, with smaller patches lost between vertices. Splitting the triangles adds vertices to paint without
		// changing the shape. Neighbouring chunks split their shared edges at the same points.
		for (int32 Spacing = Layout.CellSize; Layout.PaintCellSize > 0 && Spacing > Layout.PaintCellSize && Mesh.TriangleCount() > 0; Spacing /= 2)
		{
			SplitTriangles(Mesh);
		}

		if (Mesh.TriangleCount() > 0)
		{
			Mesh.EnableAttributes();
			FDynamicMeshNormalOverlay* const Normals = Mesh.Attributes()->PrimaryNormals();
			FDynamicMeshUVOverlay* const UVs = Mesh.Attributes()->PrimaryUV();

			// The field's normal at a vertex is smooth and the same in every chunk that shares the vertex. The vertices keep
			// it for the paint, so the paint matches across chunks however the triangles are lit.
			Mesh.EnableVertexNormals(FVector3f::UpVector);
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				Mesh.SetVertexNormal(VertexID, ComputeNormal(Field, Origin + Mesh.GetVertex(VertexID), CaveDistanceAt));
			}

			// Skirts: every open edge, where the surface leaves the chunk, gets a strip hanging from it into the rock,
			// against the normals. Where the chunk meets a finer one, the strips fill the cracks between the two surfaces,
			// and elsewhere the rock hides them. Each strip has lower corners of its own, with the normals of the corners
			// above them, so it's painted and lit like the edge it hangs from.
			TMap<int32, int32> SkirtSources;
			if (Layout.SkirtLength > 0)
			{
				TArray<TPair<FIndex2i, int32>> OpenEdges;
				for (const int32 EdgeID : Mesh.BoundaryEdgeIndicesItr())
				{
					OpenEdges.Emplace(Mesh.GetOrientedBoundaryEdgeV(EdgeID), Mesh.GetEdgeT(EdgeID).A);
				}

				const double Length = Layout.SkirtLength;
				Mesh.EnableTriangleGroups(0);
				for (const TPair<FIndex2i, int32>& OpenEdge : OpenEdges)
				{
					// The edge runs A to B in its triangle, so the strip takes it from B to A, as a neighbouring triangle
					// would. Its front then faces out of the chunk, toward the finer chunk it meets.
					const int32 A = OpenEdge.Key.A;
					const int32 B = OpenEdge.Key.B;
					const FVector3f NormalA = Mesh.GetVertexNormal(A);
					const FVector3f NormalB = Mesh.GetVertexNormal(B);
					const int32 LowA = Mesh.AppendVertex(Mesh.GetVertex(A) - FVector3d(NormalA) * Length);
					const int32 LowB = Mesh.AppendVertex(Mesh.GetVertex(B) - FVector3d(NormalB) * Length);
					Mesh.SetVertexNormal(LowA, NormalA);
					Mesh.SetVertexNormal(LowB, NormalB);
					for (const FIndex3i& Strip : { FIndex3i(B, A, LowA), FIndex3i(B, LowA, LowB) })
					{
						const int32 TriangleID = Mesh.AppendTriangle(Strip, SkirtGroup);
						if (TriangleID >= 0)
						{
							SkirtSources.Add(TriangleID, OpenEdge.Value);
						}
					}
				}
			}

			// Nothing was removed from the mesh, so vertex IDs are dense and each vertex's element ID equals its vertex ID
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				const FVector3d Local = Mesh.GetVertex(VertexID);
				if (!Layout.bFlatShading)
				{
					Normals->AppendElement(Mesh.GetVertexNormal(VertexID));
				}
				UVs->AppendElement(FVector2f(static_cast<float>(Local.X * UVScale), static_cast<float>(Local.Y * UVScale)));
			}

			// one normal for a whole face, turned to the side the field's normals face
			const auto GetFaceNormal = [&Mesh](int32 TriangleID)
			{
				const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
				const FVector3d A = Mesh.GetVertex(Triangle.A);
				const FVector3f Smooth = Mesh.GetVertexNormal(Triangle.A) + Mesh.GetVertexNormal(Triangle.B) + Mesh.GetVertexNormal(Triangle.C);
				FVector3f Face(FVector3d::CrossProduct(Mesh.GetVertex(Triangle.B) - A, Mesh.GetVertex(Triangle.C) - A));
				if (!Face.Normalize())
				{
					return Smooth.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
				}
				return FVector3f::DotProduct(Face, Smooth) < 0.0f ? -Face : Face;
			};

			for (const int32 TriangleID : Mesh.TriangleIndicesItr())
			{
				const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
				UVs->SetTriangle(TriangleID, Triangle);
				if (!Layout.bFlatShading)
				{
					Normals->SetTriangle(TriangleID, Triangle);
					continue;
				}

				// A skirt is lit like the triangle it hangs from. Each corner gets its own element, since an overlay
				// element belongs to one vertex.
				const int32* const SkirtSource = SkirtSources.Find(TriangleID);
				const FVector3f Face = GetFaceNormal(SkirtSource ? *SkirtSource : TriangleID);
				Normals->SetTriangle(TriangleID, FIndex3i(Normals->AppendElement(Face), Normals->AppendElement(Face), Normals->AppendElement(Face)));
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
			Result->PaintHash = PaintChunk(Field, *Biomes, View, Origin, Layout, Mesh);
		}

		Result->BuildSeconds = FPlatformTime::Seconds() - StartTime;
		return Result;
	}

	uint32 PaintChunk(const FRafTerrainField& Field, const FRafBiomeField& Biomes, ERafBiomeView View, const FVector& Origin, const FRafTerrainChunkLayout& Layout, FDynamicMesh3& Mesh)
	{
		if (Mesh.TriangleCount() == 0 || !Mesh.HasAttributes() || !Mesh.Attributes()->PrimaryNormals())
		{
			return 0;
		}

		const double Cell = Layout.CellSize;
		const int32 Samples = Layout.ChunkSize / Layout.CellSize + 1;
		const int32 ShapeCells = Biomes.GetGroundShapeCells(Layout.CellSize);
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

		// Each vertex's normal: the smooth one from the field that BuildChunk keeps on the vertices, which matches across
		// chunks even when the triangles are lit flat. A mesh without them falls back to whichever corner names the vertex.
		TArray<FVector3f> VertexNormals;
		VertexNormals.Init(FVector3f::UpVector, Mesh.MaxVertexID());
		if (Mesh.HasVertexNormals())
		{
			for (const int32 VertexID : Mesh.VertexIndicesItr())
			{
				VertexNormals[VertexID] = Mesh.GetVertexNormal(VertexID);
			}
		}
		else
		{
			const FDynamicMeshNormalOverlay* const Normals = Mesh.Attributes()->PrimaryNormals();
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
		}

		// A skirt's lower corners hang a skirt length into the rock, where they'd be painted as cave walls, so they take
		// the paint of the corners above them instead: back along their normals, which are those corners' normals
		TArray<bool> OnSurface;
		const bool bHasSkirts = Layout.SkirtLength > 0 && Mesh.HasTriangleGroups();
		if (bHasSkirts)
		{
			OnSurface.Init(false, Mesh.MaxVertexID());
			for (const int32 TriangleID : Mesh.TriangleIndicesItr())
			{
				if (Mesh.GetTriangleGroup(TriangleID) != SkirtGroup)
				{
					const FIndex3i Triangle = Mesh.GetTriangle(TriangleID);
					OnSurface[Triangle.A] = true;
					OnSurface[Triangle.B] = true;
					OnSurface[Triangle.C] = true;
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
			FVector3d Local = Mesh.GetVertex(VertexID);
			if (bHasSkirts && !OnSurface[VertexID])
			{
				Local += FVector3d(VertexNormals[VertexID]) * static_cast<double>(Layout.SkirtLength);
			}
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
