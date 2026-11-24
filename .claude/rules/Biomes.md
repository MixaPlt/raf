---
paths:
  - "Source/Raf/Biomes/**"
  - "Source/Raf/World/RafWorldGenerator.*"
  - "Source/Raf/World/RafTerrainChunks.*"
  - "Source/Raf/World/RafTerrainMesher.*"
  - "Source/Raf/World/RafTerrainGrid.*"
  - "Source/Raf/World/RafTerrainNoise.h"
---

# Biomes

- **The user's calls:** depth zones (shallows down to abyss) hold everywhere, and the Temperature and Richness maps pick a zone's biome. Caves have biomes of their own. The look is realistic. Biomes change surfaces, not the terrain's shape; shape per biome may come later. Phase 1 (data, painting, greybox look, debug views) is built; the realistic material and then water by depth come next.
- **Deterministic:** the generator's `BiomeLibrary` (`Content/Biomes/DA_BiomeLibrary`) compiles with the seed into an `FRafBiomeField` on every machine, so it must match everywhere. Use Raf's double-precision noise, order equal weights by index, and seed from asset names, not list order: renaming a biome asset moves its patches and changes the paint hash.
- **Painting:** worker threads paint chunks as they build (`RafTerrainPainter::PaintChunk`), which must match `FRafBiomeField::MakePoint` on near chunks. Each triangle names its four strongest surface table columns in UV1 and UV2, the same at all three corners, with weights in vertex color. Repainting changes only those and the material, never collision. The terrain material reads `SurfaceTable` and `SurfaceTableWidth`: rename them in C++ and the material together.
- **Ask `URafBiomeSubsystem`** with full positions: depth counts down from the library's Sea Level, not from Z = 0. Machines on the same build get the same answers, so server RPCs can check clients' claims with it.
- **After editing biome assets in PIE,** `raf.Biomes.Rebuild` repaints.
