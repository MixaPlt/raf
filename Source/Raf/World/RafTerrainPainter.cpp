#include "RafTerrainPainter.h"
#include "RafTerrainField.h"
#include "RafTerrainGrid.h"
#include "Algo/Sort.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Misc/Crc.h"

namespace RafTerrainPainter
{
	// inside this namespace only, so it can't reach other files when the module builds them together (unity build)
	using namespace UE::Geometry;

	namespace
	{
		/** Columns a painted triangle mixes */
		constexpr int32 PaintSlots = FRafBiomeField::MaxPaintWeights;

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
				if (Mesh.GetTriangleGroup(TriangleID) != FRafTerrainChunkLayout::SkirtGroup)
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
