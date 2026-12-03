#pragma once

#include "CoreMinimal.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "RafBiomeField.h"

class FRafTerrainField;
struct FRafTerrainChunkLayout;

/**
 *  Paints terrain chunk meshes with the surfaces of their biomes: the terrain chunk's last stage. FRafBiomeField::MakePoint
 *  answers gameplay's questions with the same corners and formulas, so what's painted is what gameplay gets.
 */
namespace RafTerrainPainter
{
	/**
	 *  Paints a chunk's mesh with Field's biomes, replacing any earlier paint. Each triangle gets the surface table
	 *  columns of the strongest FRafBiomeField::MaxPaintWeights surfaces at its corners (or biomes or zones, in the debug
	 *  views): UV1 holds the first two columns and UV2 the other two, the same at all three corners, and vertex color
	 *  holds each corner's weights for them. A skirt's lower corners are painted like the corners they hang from. Origin
	 *  is the chunk's lowest corner, which the mesh's vertices are relative to, and Layout the one it was built with.
	 *  Changes only UV1, UV2 and the colors, so the chunk's collision stays as it is. Safe to call on any thread. Returns
	 *  a hash of the paint, or 0 when Field has no biomes, which leaves the mesh as it is.
	 */
	uint32 PaintChunk(const FRafTerrainField& Field, ERafBiomeView View, const FVector& Origin, const FRafTerrainChunkLayout& Layout, UE::Geometry::FDynamicMesh3& Mesh);
}
