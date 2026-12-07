# Biomes

The ocean's biomes: depth zones that hold everywhere, biomes that two world maps pick within each zone, biomes of their own in caves, and the surfaces that cover the seafloor. They're part of the world's generation (`Generation.md`, Layers): the recipe holds them and the terrain field hands them out, as it does the ground. Every machine works them out from the world seed and the biome library, so nothing about them replicates. These are the user's design decisions:
- the world is underwater, and biomes change with depth as well as across the world
- depth zones (shallows, twilight, midnight and abyss, for example) hold everywhere, and within a zone horizontal maps pick one of its biomes
- caves have biomes of their own
- the look is realistic
- biomes change only what covers the ground, not the terrain's shape; shape per biome may come later

The work is in phases. Phase 1, built: the biome data, painting the terrain with it, a greybox look and debug views. Next: the realistic terrain material, then water that changes with depth (see Not done yet).

## Files

| File | What it is |
|---|---|
| `RafBiomeLibrary` | `URafBiomeLibrary` (`DA_BiomeLibrary`) and `FRafDepthZone`: sea level, the depth zones and their biomes, the maps, caves and the list of surfaces. |
| `RafBiomeDefinition` | `URafBiomeDefinition` (`DA_Biome_*`) and `FRafSurfaceRule`: where a biome sits on the maps, and the surface rules that cover its ground. |
| `RafSurfaceDefinition` | `URafSurfaceDefinition` (`DA_Surface_*`): a surface's name, color and roughness. |
| `RafBiomeField` | `FRafBiomeField`, the library compiled for one seed into plain data: the zones, biomes and surfaces at any point, the ground corners the paint and gameplay's queries share (`GetGroundCorners`), and the surface table the terrain material reads. The world recipe compiles it, and the terrain field hands it out (`FRafTerrainField::GetBiomes`). Safe on any thread. |
| `RafBiomeSubsystem` | `URafBiomeSubsystem`, a world subsystem that answers gameplay's questions about a place and draws `raf.World.DebugBiomes`. |
| `RafBiomesDebug` | The `raf.World.RebuildBiomes` command. Not in shipping builds. |
| `RafTerrainSurfaces` | `FRafTerrainSurfaces`, which the world generator holds: the surface table made from the field's biomes, the terrain material instance that reads it, and the paint view and version. |
| `RafTerrainPainter` | `RafTerrainPainter::PaintChunk`, which paints a terrain chunk's mesh with its field's biomes, using the same corners and formulas as `FRafBiomeField::MakePoint`. |

Painting is the terrain chunk's last stage: the world generator's `FRafTerrainChunks` paints each chunk as it's built. It's the one stage that runs again, when the view changes or the biomes are rebuilt. The noise is the terrain's own, in `RafTerrainNoise.h`.

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Every machine | Once the world generator knows the seed, its recipe compiles the **Biome Library** (`ARafWorldGenerator::BiomeLibrary`) into an `FRafBiomeField`, and the terrain field built from the recipe hands it out. The log shows the biome hash beside the terrain recipe's, then `biomes from DA_BiomeLibrary: N depth zones, N biomes, N surfaces`, with a warning for each problem in the library. The generator makes the surface table and a material instance of **Terrain Material** that reads it, and hands the field to `URafBiomeSubsystem`. Worker threads then paint each chunk as they build it. |
| Nothing replicates | Every value depends only on the seed, the library and the position, like the terrain. So every machine paints the same biomes and gives gameplay the same answers, as long as the library is the same on every machine: set it in the generator's Blueprint, never per machine. Equal biome hashes in the log show it is. |

The biome field follows the terrain's rules for staying identical on every machine: Raf's own seeded noise in double precision, one thread per chunk, and equal weights ordered by index. Seeds for surface rule patches come from the biome asset's name, so reordering the library doesn't move them.

The biome hash (`FRafWorldRecipe::GetBiomeHash`) reads the library and every data asset it names, such as biomes and surfaces, by reflection, as the recipe reads the terrain settings: numbers as their bytes and names and paths in lower case. It leaves out the seed and text, such as display names, which are for players and get localized.

### A point's biome

1. **Depth** is Sea Level minus the point's height.
2. **Depth zone.** The first zone starts at the sea surface and every other one at its **Top Depth**. A zone's top border rises and sinks by up to **Border Wobble** over stretches **Border Wobble Size** wide, so it isn't a flat plane, and it blends into the zone above over **Border Blend**. The zones hold everywhere: the same depth is the same zone anywhere in the world, give or take the wobble.
3. **Cave.** A point more than **Cave Depth** below the ground around it (the terrain's ground height, which ignores caves) is in a cave, blending in over **Cave Blend** at cave mouths. A zone's caves take its **Cave Biomes**, or its seafloor **Biomes** when it has none.
4. **Maps.** Temperature and Richness are seeded noise maps from 0 to 1, with features about **Map Size** wide; **Map Contrast** stretches them toward 0 and 1. Each biome sits at a point on the two maps (its **Temperature** and **Richness**). A place takes the biome of its zone whose point is nearest the maps' values there, and the biomes almost as near blend in, so borders are roughly **Biome Border Width** wide.

Points in open water have a zone and biomes too: the water look will use them.

### Surfaces

Each biome stacks surfaces like layers of paint: its **Base Surface** first, then its **Surface Rules** in order. Each rule lays its surface over what the layers before it left, as much as its **Opacity**, wherever all of its limits allow:
- **Slope:** 0° is ground facing straight up, 90° a vertical wall, 180° a ceiling.
- **Depth** below sea level.
- **Ground shape:** how far the ground lies above the average ground around it, within the library's **Ground Shape Radius**. Negative in hollows and valleys, positive on ridges and crests.
- **Patches:** 3D noise **Patch Size** wide that covers about **Patch Coverage** of the allowed ground.

Every limit fades over its blend, half on each side of its edge. A place's surfaces are its biomes' stacks, weighted by how much of the place each biome covers.

The rules run in C++, not in the terrain material, so `GetSurfaceAt` gives gameplay the surface that's drawn there, except near a border between surfaces or a slope limit. There the two can differ: the paint runs the rules at vertices, about 4 m apart, with the field's smooth normals, and blends them across each triangle, while `GetSurfaceAt` runs them at the exact point with the normal it's given. The cost is that a changed rule shows only after `raf.World.RebuildBiomes` or a new PIE run.

### Painting chunks

`RafTerrainPainter::PaintChunk` works out what each vertex has: up to four columns of the surface table, strongest first. Each triangle then takes the four strongest over its three corners, so all three corners blend the same columns and the values interpolate cleanly:
- **UV1** holds the first two columns and **UV2** the other two, the same at all three corners.
- **Vertex color** (RGBA) holds each corner's weights for them.

A vertex's ground height and ground shape come from the corners of the terrain's cell grid around it. `PaintChunk` takes its chunk's corners, and `FRafBiomeField::MakePoint` the four around a point, from one function (`FRafBiomeField::GetGroundCorners`), and each blends them the same way. A vertex on a face that two chunks share uses the same corners in both, so the paint matches across chunk borders. The two blends must stay alike, or gameplay's queries and the paint get different ground heights and shapes.

Far chunks, past the generator's Detail Radius (see `README.md`), have cells twice as big, and their paint follows from that:
- **Finer paint.** They split each triangle into four before painting, so their vertices are about as far apart as a near chunk's. Painted at their own 8 m cells, patches smaller than about 16 m showed as bigger blotches than on near chunks.
- **Coarser corners.** Their ground heights and shapes come from their own 8 m cell grid, which keeps the cave paint off their seafloor. So their paint can differ a little from what gameplay's queries report, which use the near cells. Nothing in gameplay asks about far chunks.
- **Skirts.** A skirt's lower corners hang a cell into the rock, where they'd count as cave walls, so they're painted like the corners they hang from.

A vertex shares its UV and color elements between the triangles that blend the same columns. The render buffers have three vertices per triangle anyway, so painting adds no vertices.

Repainting rewrites UV1, UV2 and the colors only, so the generator rebuilds the chunk's render proxy but never its collision. It repaints every chunk when `raf.World.BiomeView` changes or `raf.World.RebuildBiomes` runs, and a chunk that was building meanwhile is repainted when it's added.

### The surface table and the terrain material

The generator makes the surface table at play start: a float texture `FRafBiomeField::TableRows` (4) pixels high with one column per entry. Row 0 holds each column's linear color in RGB and its roughness in A; rows 1 to 3 are zero, kept for textures. The columns are, in order:
1. the missing color (magenta): ground that no biome covers, such as in a zone without biomes or under a biome without a base surface
2. each surface's own color, in the order of the library's Surfaces
3. a debug color per surface
4. a debug color per biome
5. a debug color per depth zone
6. the cave view's two colors: seafloor (blue) and cave (orange)

The terrain material, `M_Terrain` in `Content/World/Biomes`, reads it:
- The generator sets two parameters on its material instance: the texture `SurfaceTable` and the scalar `SurfaceTableWidth` (the number of columns). Like reflected names, these are an API between the C++ (`FRafTerrainSurfaces::SurfaceTableParameterName` and `SurfaceTableWidthParameterName`) and the asset.
- For each of the four slots it takes the column (UV1's X and Y, then UV2's X and Y, rounded) and the weight (vertex color R, G, B, A). It samples row 0 at ((column + 0.5) / SurfaceTableWidth, 0.125) without filtering.
- It blends the four samples by weight, divided by the weights' sum since 8-bit colors don't add up exactly. The result's RGB is the base color and its A the roughness.

A material without a `SurfaceTable` parameter still works but can't show the surfaces, and the generator logs a warning.

**Detail finer than the paint.** The paint is per vertex, about a cell (4 m) apart, and blended straight across each triangle, so on its own it looks like a blurry low-resolution texture. `M_Terrain` adds detail per pixel, in the Custom node `SampleSurfaceTable`:
- **Crisp borders.** Where the paint blends surfaces, tiling noise picks the winner per pixel, a height blend: each surface's weight plus noise, and only those within **TransitionSoftness** of the highest show. Each surface gets its own noise pattern, offset by its column, so a surface looks the same wherever it is. **TransitionNoise** sets how far the noise moves the borders (0 brings back the soft paint), and **TransitionScale** the noise tile's width in meters.
- **Detail within a surface.** Finer noise brightens and darkens each surface by up to **DetailStrength**, with a tile **DetailScale** meters wide. Real textures replace it in phase 2.
- **Mapping.** The noise is projected from three sides (triplanar), so cliffs and cave walls don't stretch. It uses world-aligned meters: UV0 is X and Y from the chunk's corner, and Z the height. Chunks start at whole multiples of the chunk size, 64 m on `BP_WorldGenerator`, and far chunks at multiples of twice that, so a tile size that divides 64 m (0.5, 1, 2, 4, 8, 16 or 32 m) continues across chunk borders; other sizes show seams there.
- **Parameters.** These are the material's parameters (group Surface Detail), along with **SurfaceNoise**, the noise texture (`/Engine/MaterialTemplates/Textures/T_Noise01` for now). To tune them, change the material, or make a material instance and set it as the generator's Terrain Material: the generator's instance inherits from whichever it's given.

### Debug views

`raf.World.BiomeView` repaints the chunks with debug columns instead of surfaces: 1 a color per surface, 2 per biome, 3 per depth zone, 4 caves. The material doesn't change, since it only shows the table's colors. `raf.World.DebugBiomes` lists the colors' names on screen.

### Gameplay's questions

`URafBiomeSubsystem` answers them, in Blueprint too:
- `GetDepth`: how far below sea level a place is.
- `GetBiomeAt`: the biome that covers most of a place, in open water or on the ground.
- `GetSurfaceAt`: the surface that covers most of the ground at a place, given the ground's normal there (a hit's Impact Normal).
- `GetDepthZoneNameAt`: the name of the zone a place is mostly in.

Pass the full position, since depth matters. The answers are the same on every machine, so a server RPC can check what a client claims about a place, such as the surface of a sample. C++ can get all the weights with `URafBiomeSubsystem::MakePoint` and the `FRafBiomeField` functions.

## Making content

Assets go in `Content/World/Biomes`.

1. **Surfaces.** For each surface, make a Data Asset of class **Raf Surface Definition** in `Content/World/Biomes/Surfaces`, named `DA_Surface_<Name>`. Set its **Display Name**, **Color** (linear) and **Roughness**.
2. **Biomes.** For each biome, make a **Raf Biome Definition** in `Content/World/Biomes/Biomes`, named `DA_Biome_<Name>`. Set where it sits on the maps (**Temperature**, **Richness**), its **Base Surface**, and any **Surface Rules**.
3. **Library.** Make a **Raf Biome Library**, `Content/World/Biomes/DA_BiomeLibrary`. Set **Sea Level**, then add **Zones** from the surface down. Each zone gets a **Display Name**, **Top Depth**, **Border Wobble**, **Border Blend**, its seafloor **Biomes** and its **Cave Biomes**. List every surface in **Surfaces**: their order will be the order of the texture arrays.
4. **World generator.** In `BP_WorldGenerator`, set **Biome Library** to `DA_BiomeLibrary` and **Terrain Material** to `M_Terrain`.

**The greybox content** (placeholders to rename or replace):
- **Surfaces:** sand, coral rubble, algae mat, rock, silt, bacterial mat, ooze, basalt, sulfur and crystal, as flat colors.
- **Zones:** today's terrain lies between about −60 m and +210 m, so `DA_BiomeLibrary` puts sea level at 200 m and squeezes the zones in:
  - Shallows from the surface, on the mountains: coral reef, kelp forest and sand flats.
  - Twilight from 140 m deep, on the hills: silt slopes and sponge garden.
  - Midnight from 200 m deep, in the valleys and plains: ooze plain and vent field.
- **Caves:** every zone's caves are crystal caves or lava tubes.
- **Map Size:** 500 m, small enough that several biomes fit within the 250 m generation radius. A real world will want it larger.

**Tuning during PIE.** Biome assets aren't copied for PIE, so edits to them reach the running game. Edit a surface, biome or the library while PIE runs, then run `raf.World.RebuildBiomes` in each window (`raf.Debug.ExecOn 0 raf.World.RebuildBiomes`, then instance 1). The log names any problem with the library.

## Testing

In PIE with Net Mode "Play As Listen Server" and 2 players, in `Lvl_WorldGenTest`:
- **Log.** Both machines log the same biome hash beside the terrain recipe, and `biomes from DA_BiomeLibrary` with the same counts. Warnings name problems in the library.
- **Debug views.** `raf.World.BiomeView 3` paints the depth zones. Both windows show the same bands at the same places, the borders wavy rather than flat. `2` paints biomes, `4` caves (blue seafloor, orange caves), `1` surfaces, and `0` goes back. Magenta is ground no biome covers.
- **At a place.** `raf.World.DebugBiomes 1` shows, at your view: the depth, zone, map values and biome, then where the view meets the terrain: the slope, ground shape, biome and surfaces, with a yellow mark. Two windows looking at the same place show the same values.
- **Identical paint.** `raf.World.ChunkHash X Y` in both windows (`raf.Debug.ExecOn 0 …`, then 1) logs equal hashes and equal paint hashes.
- **Aboard a moving `BP_GreyboxVehicle`.** The terrain's surfaces stay where they are as the vehicle moves over them, in both windows.
- **Tuning.** Change a surface's Color during PIE and run `raf.World.RebuildBiomes` in each window: the surface changes color without the terrain flickering or anyone falling through, both windows log the same new biome hash, and `raf.World.Verify` passes.
- **Speed.** The log line `the terrain around the players is ready` gives the time per chunk on a worker thread. Painting adds to it; it was about 4 ms without biomes.

## Not done yet

- **The realistic terrain material** (phase 2):
  - texture arrays with one slice per surface, in the order of the library's Surfaces, and texture fields on surfaces
  - an editor button that builds the arrays
  - triplanar projection, height blending, and large-scale variation against tiling
  - the table's rows 1 to 3 for each surface's tile size, slice and blend settings
- **Water by depth** (phase 3): visibility, color, absorption and remaining sunlight per zone and biome, applied from each player's camera. It starts from the level's underwater lighting (`README.md`, Setting it up: Fog and Lighting): no sun, a uniform Sky Light whose color and intensity set the ambient, and fog with its own color. Those are the values it would vary by zone and biome, and remaining sunlight in the shallows would be a new light it drives.
- **Later:** scattered rocks, kelp, coral and vents (PCG), research targets per biome, terrain shape per biome, ambient sound.
- **Speed.** Painting works out the maps and rules at every vertex. If chunk builds get slow, work the maps out on the cell grid and blend them instead.
- **Saved worlds** keep only their seed, so changing the library repaints them.
