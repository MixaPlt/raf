#include "RafTerrainMesher.h"
#include "RafTerrainField.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Generators/MarchingCubes.h"
#include "HAL/PlatformTLS.h"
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

		/**
		 *  Cave distances (FRafTerrainField::GetCaveDistance) on a grid around a chunk, blended between its points. The
		 *  grid is aligned to the world, not the chunk, so neighbouring chunks with the same step blend the same points
		 *  along their shared faces and their surfaces meet. A point is worked out the first time it's read: with cells two
		 *  or more steps wide, marching cubes reads only the points around its cells' corners (about a ninth of them with
		 *  4 m cells on the 2 m grid, more when the cells aren't a whole number of steps), and the normals a few around
		 *  each vertex, so most of the grid is never needed. With finer cells, marching cubes would read nearly every
		 *  point, so WorkOutAll works them all out up front instead. The cave graph is gathered for the whole grid the first
		 *  time a point is read, and each block of GraphBlock points along each side takes its share of it the first time
		 *  one of its points is, so a lookup weighs only the few edges near its block, without the layers' caches. Reading
		 *  a point can write it, so one grid must only be read from the thread that set it up (checked whenever a point is
		 *  worked out, and on every read in debug builds).
		 */
		struct FCaveGrid
		{
			const FRafTerrainField* Field = nullptr;
			double Step = FRafTerrainField::CaveGridStep;
			int64 FirstX = 0;
			int64 FirstY = 0;
			int64 FirstZ = 0;
			int32 CountX = 0;
			int32 CountY = 0;
			int32 CountZ = 0;
			/** The distance at each point, once it's been read */
			TArray<float> Distances;
			/** Which points of Distances have been worked out, until WorkOutAll has done them all */
			TBitArray<> KnownPoints;
			/** The ground height above each column of points, worked out with the column's first point */
			TArray<double> GroundHeights;
			/** Which columns of GroundHeights have been worked out */
			TBitArray<> KnownColumns;
			/** Points along each side of the blocks the cave graph is filtered for */
			static constexpr int32 GraphBlock = 8;
			/** The cave graph every point of the grid can look at, once a point has been read */
			FRafTerrainField::FCaveGraphCells Graph;
			bool bGraphGathered = false;
			/** The part of Graph each block of points can look at, once one of its points has been read */
			TArray<FRafTerrainField::FCaveGraphCells> BlockGraphs;
			TBitArray<> KnownBlocks;
			int32 BlocksX = 0;
			int32 BlocksY = 0;
			int32 BlocksZ = 0;
			/** Whether WorkOutAll has worked out every point, so reads need no check */
			bool bAllKnown = false;
			/** The thread that set the grid up, the only one that may read it */
			uint32 ThreadId = 0;

			/** Sets up a grid of InStep from Min to Max, whose points are worked out as they're read */
			void Init(const FRafTerrainField& InField, const FVector& Min, const FVector& Max, double InStep)
			{
				Field = &InField;
				ThreadId = FPlatformTLS::GetCurrentThreadId();
				Step = InStep;
				FirstX = FMath::FloorToInt64(Min.X / Step);
				FirstY = FMath::FloorToInt64(Min.Y / Step);
				FirstZ = FMath::FloorToInt64(Min.Z / Step);
				CountX = static_cast<int32>(FMath::CeilToInt64(Max.X / Step) - FirstX) + 1;
				CountY = static_cast<int32>(FMath::CeilToInt64(Max.Y / Step) - FirstY) + 1;
				CountZ = static_cast<int32>(FMath::CeilToInt64(Max.Z / Step) - FirstZ) + 1;
				Distances.SetNumUninitialized(CountX * CountY * CountZ);
				KnownPoints.Init(false, Distances.Num());
				GroundHeights.SetNumUninitialized(CountX * CountY);
				KnownColumns.Init(false, GroundHeights.Num());
				BlocksX = FMath::DivideAndRoundUp(CountX, GraphBlock);
				BlocksY = FMath::DivideAndRoundUp(CountY, GraphBlock);
				BlocksZ = FMath::DivideAndRoundUp(CountZ, GraphBlock);
				BlockGraphs.SetNum(BlocksX * BlocksY * BlocksZ);
				KnownBlocks.Init(false, BlockGraphs.Num());
			}

			/** Returns where the grid point X, Y, Z lies */
			FVector GetPoint(int32 X, int32 Y, int32 Z) const
			{
				return FVector(static_cast<double>(FirstX + X), static_cast<double>(FirstY + Y), static_cast<double>(FirstZ + Z)) * Step;
			}

			/**
			 *  Returns the cave graph the grid point X, Y, Z looks at: its block's share of the grid's, gathering the grid's
			 *  and filtering the block's the first time
			 */
			const FRafTerrainField::FCaveGraphCells& GetGraph(int32 X, int32 Y, int32 Z)
			{
				const int32 BlockX = X / GraphBlock;
				const int32 BlockY = Y / GraphBlock;
				const int32 BlockZ = Z / GraphBlock;
				const int32 Block = BlockX + BlocksX * (BlockY + BlocksY * BlockZ);
				if (!KnownBlocks[Block])
				{
					if (!bGraphGathered)
					{
						Field->GatherCaveGraph(GetPoint(0, 0, 0), GetPoint(CountX - 1, CountY - 1, CountZ - 1), Graph);
						bGraphGathered = true;
					}
					const FIntVector BlockFirst(BlockX * GraphBlock, BlockY * GraphBlock, BlockZ * GraphBlock);
					const FIntVector BlockLast(FMath::Min(BlockFirst.X + GraphBlock, CountX) - 1, FMath::Min(BlockFirst.Y + GraphBlock, CountY) - 1, FMath::Min(BlockFirst.Z + GraphBlock, CountZ) - 1);
					Field->FilterCaveGraph(Graph, GetPoint(BlockFirst.X, BlockFirst.Y, BlockFirst.Z), GetPoint(BlockLast.X, BlockLast.Y, BlockLast.Z), BlockGraphs[Block]);
					KnownBlocks[Block] = true;
				}
				return BlockGraphs[Block];
			}

			int32 GetIndex(int32 X, int32 Y, int32 Z) const
			{
				return X + CountX * (Y + CountY * Z);
			}

			/** Works out every point of the grid, column by column, so later reads need no check */
			void WorkOutAll()
			{
				check(FPlatformTLS::GetCurrentThreadId() == ThreadId);
				for (int32 Y = 0; Y < CountY; ++Y)
				{
					for (int32 X = 0; X < CountX; ++X)
					{
						const double WorldX = static_cast<double>(FirstX + X) * Step;
						const double WorldY = static_cast<double>(FirstY + Y) * Step;
						const double Ground = Field->GetGroundHeight(WorldX, WorldY);
						for (int32 Z = 0; Z < CountZ; ++Z)
						{
							const double WorldZ = static_cast<double>(FirstZ + Z) * Step;
							Distances[GetIndex(X, Y, Z)] = static_cast<float>(Field->GetCaveDistance(FVector(WorldX, WorldY, WorldZ), Ground, GetGraph(X, Y, Z)));
						}
					}
				}
				bAllKnown = true;
			}

			/** Returns the cave distance at the grid point X, Y, Z, working it out the first time it's read */
			double At(int32 X, int32 Y, int32 Z)
			{
				checkSlow(FPlatformTLS::GetCurrentThreadId() == ThreadId);
				const int32 Index = GetIndex(X, Y, Z);
				if (!bAllKnown && !KnownPoints[Index])
				{
					// in every build but shipping, since working a point out costs far more than the check
					check(FPlatformTLS::GetCurrentThreadId() == ThreadId);
					const double WorldX = static_cast<double>(FirstX + X) * Step;
					const double WorldY = static_cast<double>(FirstY + Y) * Step;
					const int32 Column = X + CountX * Y;
					if (!KnownColumns[Column])
					{
						GroundHeights[Column] = Field->GetGroundHeight(WorldX, WorldY);
						KnownColumns[Column] = true;
					}
					const double WorldZ = static_cast<double>(FirstZ + Z) * Step;
					Distances[Index] = static_cast<float>(Field->GetCaveDistance(FVector(WorldX, WorldY, WorldZ), GroundHeights[Column], GetGraph(X, Y, Z)));
					KnownPoints[Index] = true;
				}
				return static_cast<double>(Distances[Index]);
			}

			/**
			 *  Returns the cave distance at Position, blended from the eight grid points around it. A point whose weight is
			 *  exactly 0 isn't read, so a position on a grid point reads only that point and gives back exactly its value.
			 *  Skipping it gives what blending with a weight of 0 gives, apart from the sign of a zero, which nothing after
			 *  tells apart.
			 */
			double Sample(const FVector& Position)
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

				if (bAllKnown)
				{
					// With every point known, blending all eight without checks or branches is quickest for the fine cells
					// that work the whole grid out up front
					checkSlow(FPlatformTLS::GetCurrentThreadId() == ThreadId);
					const auto Read = [this](int32 PointX, int32 PointY, int32 PointZ) { return static_cast<double>(Distances[GetIndex(PointX, PointY, PointZ)]); };
					const auto BlendX = [&Read, X, Tx](int32 PointY, int32 PointZ) { return (1.0 - Tx) * Read(X, PointY, PointZ) + Tx * Read(X + 1, PointY, PointZ); };
					const double Low = (1.0 - Ty) * BlendX(Y, Z) + Ty * BlendX(Y + 1, Z);
					const double High = (1.0 - Ty) * BlendX(Y, Z + 1) + Ty * BlendX(Y + 1, Z + 1);
					return (1.0 - Tz) * Low + Tz * High;
				}

				const auto AlongX = [this, X, Tx](int32 PointY, int32 PointZ)
				{
					if (Tx == 0.0)
					{
						return At(X, PointY, PointZ);
					}
					if (Tx == 1.0)
					{
						return At(X + 1, PointY, PointZ);
					}
					return (1.0 - Tx) * At(X, PointY, PointZ) + Tx * At(X + 1, PointY, PointZ);
				};
				const auto AlongY = [&AlongX, Y, Ty](int32 PointZ)
				{
					if (Ty == 0.0)
					{
						return AlongX(Y, PointZ);
					}
					if (Ty == 1.0)
					{
						return AlongX(Y + 1, PointZ);
					}
					return (1.0 - Ty) * AlongX(Y, PointZ) + Ty * AlongX(Y + 1, PointZ);
				};
				if (Tz == 0.0)
				{
					return AlongY(Z);
				}
				if (Tz == 1.0)
				{
					return AlongY(Z + 1);
				}
				return (1.0 - Tz) * AlongY(Z) + Tz * AlongY(Z + 1);
			}

			/**
			 *  Returns the lowest cave distance among the grid points in and just around the box from Min to Max, working
			 *  out any not read yet
			 */
			double GetMinimum(const FVector& Min, const FVector& Max)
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
							Lowest = FMath::Min(Lowest, At(X, Y, Z));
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

		/** Ground heights at every cell corner of a chunk's footprint, including the edges it shares with its neighbours */
		struct FGroundSamples
		{
			/** The heights, one row of corners along X after another */
			TArray<double> Heights;
			/** The lowest and highest of them */
			double Min = TNumericLimits<double>::Max();
			double Max = TNumericLimits<double>::Lowest();
		};

		/** Samples the ground height at every cell corner of the footprint of the chunk whose lowest corner is Origin */
		FGroundSamples SampleGround(const FRafTerrainField& Field, const FVector& Origin, double Cell, int32 Samples)
		{
			FGroundSamples Ground;
			Ground.Heights.SetNumUninitialized(Samples * Samples);
			for (int32 Y = 0; Y < Samples; ++Y)
			{
				for (int32 X = 0; X < Samples; ++X)
				{
					const double Height = Field.GetGroundHeight(Origin.X + X * Cell, Origin.Y + Y * Cell);
					Ground.Heights[X + Y * Samples] = Height;
					Ground.Min = FMath::Min(Ground.Min, Height);
					Ground.Max = FMath::Max(Ground.Max, Height);
				}
			}
			return Ground;
		}

		/**
		 *  Runs marching cubes over the chunk from Origin to Top and adds its surface to Mesh, relative to Origin, leaving
		 *  out the slivers physics would. Returns how many triangles the mesh refused. Mesh stays empty when only slivers
		 *  came out.
		 */
		int32 MeshSurface(const FRafTerrainField& Field, const FGroundSamples& Ground, TFunctionRef<double(const FVector&)> CaveDistanceAt,
			const FVector& Origin, const FVector& Top, double Cell, int32 Samples, FDynamicMesh3& Mesh)
		{
			FMarchingCubes MarchingCubes;
			// marching cubes makes (width / cube size) + 1 cells along each axis, so stopping one cell short covers exactly the chunk
			MarchingCubes.Bounds = FAxisAlignedBox3d(Origin, Top - FVector(Cell));
			MarchingCubes.CubeSize = Cell;
			MarchingCubes.IsoValue = 0.0;
			MarchingCubes.RootMode = ERootfindingModes::SingleLerp;
			// The whole chunk is already one worker task, and one thread keeps the output order the same on every machine.
			// The cave grid also needs it: it works out its points as they're read.
			MarchingCubes.bParallelCompute = false;
			MarchingCubes.Implicit = [&Field, &Ground, &CaveDistanceAt, Origin, Cell, Samples](FVector3d Position) -> double
			{
				// corners lie exactly on the footprint's sample grid, where the ground height is already known
				const int32 X = FMath::RoundToInt32((Position.X - Origin.X) / Cell);
				const int32 Y = FMath::RoundToInt32((Position.Y - Origin.Y) / Cell);
				const bool bOnGrid = X >= 0 && X < Samples && Y >= 0 && Y < Samples
					&& Position.X == Origin.X + Cell * X && Position.Y == Origin.Y + Cell * Y;
				const double GroundHeight = bOnGrid ? Ground.Heights[X + Y * Samples] : Field.GetGroundHeight(Position.X, Position.Y);
				return Field.GetDensity(Position, GroundHeight, CaveDistanceAt(Position));
			};
			MarchingCubes.Generate();

			// The vertices on a face shared with another chunk sit at identical positions in both, so no crack shows
			for (const FVector3d& Vertex : MarchingCubes.Vertices)
			{
				Mesh.AppendVertex(Vertex - Origin);
			}
			int32 RejectedCount = 0;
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
					++RejectedCount;
				}
			}
			if (Mesh.TriangleCount() == 0)
			{
				// slivers alone leave nothing to show or stand on, so the chunk is empty, like one of only water or only rock
				Mesh.Clear();
			}
			return RejectedCount;
		}

		/**
		 *  Gives every vertex the field's normal there. It's smooth and the same in every chunk that shares the vertex, so
		 *  the paint, which reads it, matches across chunks however the triangles are lit.
		 */
		void SetVertexNormals(const FRafTerrainField& Field, const FVector& Origin, TFunctionRef<double(const FVector&)> CaveDistanceAt, FDynamicMesh3& Mesh)
		{
			Mesh.EnableVertexNormals(FVector3f::UpVector);
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				Mesh.SetVertexNormal(VertexID, ComputeNormal(Field, Origin + Mesh.GetVertex(VertexID), CaveDistanceAt));
			}
		}

		/**
		 *  Hangs a skirt from every open edge of Mesh, where the surface leaves the chunk: a strip reaching Length into the
		 *  rock, against the normals. Where the chunk meets a finer one, the strips fill the cracks between the two
		 *  surfaces, and elsewhere the rock hides them. Each strip has lower corners of its own, with the normals of the
		 *  corners above them, so it's painted and lit like the edge it hangs from. Returns the surface triangle each skirt
		 *  triangle hangs from.
		 */
		TMap<int32, int32> AddSkirts(FDynamicMesh3& Mesh, double Length)
		{
			TArray<TPair<FIndex2i, int32>> OpenEdges;
			for (const int32 EdgeID : Mesh.BoundaryEdgeIndicesItr())
			{
				OpenEdges.Emplace(Mesh.GetOrientedBoundaryEdgeV(EdgeID), Mesh.GetEdgeT(EdgeID).A);
			}

			TMap<int32, int32> SkirtSources;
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
					const int32 TriangleID = Mesh.AppendTriangle(Strip, FRafTerrainChunkLayout::SkirtGroup);
					if (TriangleID >= 0)
					{
						SkirtSources.Add(TriangleID, OpenEdge.Value);
					}
				}
			}
			return SkirtSources;
		}

		/**
		 *  Sets UV0, in meters from the chunk's corner, and the normals the triangles are lit with: the vertices' smooth
		 *  ones, or with bFlatShading one per face. A skirt is lit like the triangle SkirtSources says it hangs from.
		 */
		void SetShading(FDynamicMesh3& Mesh, const TMap<int32, int32>& SkirtSources, bool bFlatShading)
		{
			FDynamicMeshNormalOverlay* const Normals = Mesh.Attributes()->PrimaryNormals();
			FDynamicMeshUVOverlay* const UVs = Mesh.Attributes()->PrimaryUV();

			// Nothing was removed from the mesh, so vertex IDs are dense and each vertex's element ID equals its vertex ID
			for (int32 VertexID = 0; VertexID < Mesh.MaxVertexID(); ++VertexID)
			{
				const FVector3d Local = Mesh.GetVertex(VertexID);
				if (!bFlatShading)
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
				if (!bFlatShading)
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

		/** Returns a hash of the chunk's coordinates, its vertex positions and its triangles */
		uint32 HashMesh(const FIntVector& Chunk, const FDynamicMesh3& Mesh)
		{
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
			return Hash;
		}
	}

	TSharedRef<FRafTerrainChunkMesh> BuildChunk(const FRafTerrainField& Field, FIntVector Chunk, const FRafTerrainChunkLayout& Layout)
	{
		TSharedRef<FRafTerrainChunkMesh> Result = MakeShared<FRafTerrainChunkMesh>();
		Result->Chunk = Chunk;

		const double Size = Layout.ChunkSize;
		const double Cell = Layout.CellSize;
		const int32 Samples = Layout.ChunkSize / Layout.CellSize + 1;
		const FVector Origin(Chunk.X * Size, Chunk.Y * Size, Chunk.Z * Size);
		const FVector Top = Origin + FVector(Size);
		Result->Origin = Origin;

		const FGroundSamples Ground = SampleGround(Field, Origin, Cell, Samples);

		// Above the ground there's only water, whatever the caves do, and below it only rock, except where a cave comes
		// near enough to round into the rock. So a chunk holds a surface only where it reaches the ground or a cave, and
		// the rest are all water or all rock. Chunks above the ground are the most common and are done here.
		const bool bAboveGround = Origin.Z > Ground.Max + Cell;
		bool bHasSurface = !bAboveGround && Top.Z >= Ground.Min - Cell;

		// cave distances on a grid over the chunk, a step beyond it so the normals' samples stay inside, worked out as
		// they're read
		const bool bCaves = Field.GetSettings().bCaves && !bAboveGround;
		FCaveGrid Caves;
		if (bCaves)
		{
			const double Step = Layout.CaveStep;
			Caves.Init(Field, Origin - FVector(Step), Top + FVector(Step), Step);

			// Below the ground, only sampling the caves shows whether one comes near. With cells two or more grid steps
			// wide, marching cubes' corners read only part of the grid (a ninth with 4 m cells on the 2 m grid), and in
			// solid rock it finds no surface, so it simply runs. Finer cells' corners would read nearly every point
			// anyway, so the whole grid is worked out up front, as before, and rules caves out first: blending never goes
			// below the lowest grid point around it.
			if (Layout.CellSize >= 2 * Layout.CaveStep)
			{
				bHasSurface = true;
			}
			else
			{
				Caves.WorkOutAll();
				const double CaveNear = Field.GetSettings().CaveEdgeRounding + Step;
				bHasSurface = bHasSurface || Caves.GetMinimum(Origin, Top) <= CaveNear;
			}
		}
		const auto CaveDistanceAt = [&Caves, bCaves](const FVector& Position)
		{
			return bCaves ? Caves.Sample(Position) : FRafTerrainField::FarFromCaves;
		};

		FDynamicMesh3& Mesh = Result->Mesh;
		if (bHasSurface)
		{
			Result->RejectedTriangleCount = MeshSurface(Field, Ground, CaveDistanceAt, Origin, Top, Cell, Samples, Mesh);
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
			SetVertexNormals(Field, Origin, CaveDistanceAt, Mesh);
			const TMap<int32, int32> SkirtSources = Layout.SkirtLength > 0 ? AddSkirts(Mesh, Layout.SkirtLength) : TMap<int32, int32>();
			SetShading(Mesh, SkirtSources, Layout.bFlatShading);
		}

		Result->Hash = HashMesh(Chunk, Mesh);
		return Result;
	}
}
