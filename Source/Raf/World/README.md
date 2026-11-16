# World

The terrain players swim over. It's generated at runtime from a seed, with hills, mountains and a lattice of caves. Every machine builds the same terrain from the seed the server picks, so the seed is the only thing that replicates. These are the user's design decisions:
- every new world gets its own seed, and a saved world keeps it (see `Source/Raf/Save`)
- the world is endless
- the terrain is static: nothing digs into it or builds onto it
- there's no distant terrain: the world ends at the generation radius, and fog hides the edge
- caves are tunnels along the edges of a 3D Voronoi diagram, chosen over Perlin worms and over chambers joined by tunnels. They go down without end. The user then made the tunnels four times bigger and the cells six times bigger than the C++ defaults: `BP_WorldGenerator` sets cells 576 × 576 × 288 m and tunnel radii of 20–48 m, where the defaults are 96 × 96 × 48 m and 5–12 m. Where tunnels met at sharp angles with loose pieces of surface, the user asked for a minimum distance between cell points (Cave Min Point Spacing).
- chunks are cubes, so the world has no top or bottom. Underwater nobody sees far, so terrain is generated only within a sphere around each player.
- the rock is sharp and faceted: 4 m cells, flat shading, and ridged cave walls, with the seafloor left smooth
- 12% of the Voronoi cells are hollow: large open caves that the tunnels lead into. They keep a roof of rock, so they never break through the seafloor.
- the user then doubled the draw distance to 300 m, and then asked for 500 m with full detail only within 200 m: `BP_WorldGenerator` generates within 500 m in 64 m chunks, with far chunks (128 m wide, 8 m cells) past 200 m, and `Lvl_WorldGenTest`'s fog thins to match. The C++ defaults are still 150 m and 32 m, with no far chunks. The generator placed in `Lvl_WorldGenTest` overrode Chunk Size to 128 m until a save on 2026-11-15 dropped that, and the user then kept the Blueprint's 64 m there (2026-11-16).

## Files

| File | What it is |
|---|---|
| `RafWorldGenerator` | `ARafWorldGenerator`, the actor placed in a level as `BP_WorldGenerator`. It holds the settings and the replicated seed, and each frame runs the parts below: it lists the sources, adds finished chunks, updates the streaming and starts builds. With a **Biome Library**, its `FRafTerrainSurfaces` (in `Source/Raf/Biomes`) compiles the biomes and makes the surface table and the terrain material instance. |
| `RafTerrainGrid` | `FRafTerrainGrid`: how the world is cut into chunks at each level of detail (`ERafTerrainLod`), with chunk coordinates, origins, distances and blocks. `FRafTerrainChunkLayout` says how a level of detail builds its chunks. |
| `RafTerrainStreaming` | `RafTerrainStreaming`: the places a machine needs terrain around (`GatherSources`), and which near chunks and blocks they want (`FindWanted`). |
| `RafTerrainChunks` | `FRafTerrainChunks`: the chunks a machine has, near and far, the build queue and worker tasks, the blocks and their swaps between near and far, and repainting. |
| `RafTerrainChunkComponent` | `RafTerrainChunkComponent`: turns a finished chunk into its component, with the name every machine agrees on, and removes it again. |
| `RafTerrainSettings.h` | `FRafTerrainSettings`, the terrain's tunables, which the generator's **Terrain** holds. |
| `RafTerrainField` | `FRafTerrainField`, the terrain's shape as a density field: the ground from seeded noise, with the caves carved out of it. It holds the layers made from its settings and seed (see Layers). |
| `RafTerrainCaves` | `FRafTerrainCaves`, the caves: the distance to the nearest cave wall, measured from the exact cave graph (`GetDistance`), with what a box of lookups gathers from the graph once (`GatherGraph`) and a block inside it takes its share of (`FilterGraph`). It holds the three cave layers. |
| `RafCaveSites` | `FRafCaveSites`, the cave sites layer: the Voronoi cell points, in tiles of 4 × 4 × 4 cells, with their spacing and hollow cells, and the lookups the other cave layers and the tools share (the sites within a radius, the nearest site). |
| `RafVoronoiCell` | `FRafVoronoiCell`, an exact Voronoi cell clipper: it cuts one site's cell with other sites, decides with exact predicates, breaks exact ties by the sites' IDs, and gives the cell in a canonical form that every cell sharing a vertex agrees on. It knows nothing about caves. |
| `RafCaveCells` | `FRafCaveCells`, the cave cells layer: each cave site's exact Voronoi cell. |
| `RafCaveGraph` | `FRafCaveGraph`, the cave graph layer: the cells' edges, where the tunnels run, each owned by the lowest of its three sites, with its junctions and tags. |
| `RafWorldLayer.h` | `IRafWorldLayer`, what every layer offers the tools, and `TRafLayerCache`, the cache a layer keeps its pieces in, which any thread can fill and which builds each piece once. |
| `RafWorldRecipe` | `FRafWorldRecipe`: everything the terrain is generated from, apart from the biomes, and its hash. It corrects settings that are out of range or contradict each other. |
| `RafTerrainNoise.h` | Raf's seeded noise in double precision, shared by the terrain and the biomes. Changing it changes every world, saved ones included. |
| `RafTerrainMesher` | `RafTerrainMesher::BuildChunk`, which meshes one chunk with the engine's marching cubes (`FMarchingCubes` in GeometryCore) on a worker thread, with the skirts and the finer triangles far chunks need for their paint. Its steps, in order: sample the ground, set up the cave grid (whose points are worked out as they're read), run marching cubes, split for the paint, set the vertex normals, hang the skirts, set the shading, and hash. `FRafTerrainChunks::BuildChunk` then has `RafTerrainPainter` (in `Source/Raf/Biomes`) paint the chunk. |
| `RafWorldDebug` | `FRafWorldDebugViews`, which draws `raf.World.Debug`, `raf.World.DebugCaves` and `raf.World.DebugCaveGraph`, and the `raf.World.ChunkHash`, `raf.World.HashArea`, `raf.World.TestCaveCells`, `raf.World.Layers` and `raf.World.Verify` console commands, which aren't in shipping builds. |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Picks the seed at play start: the saved world's seed when the world save loaded one (`URafSaveSubsystem::GetSavedSeed`), else `raf.World.Seed` if set, then the generator's **Fixed Seed**, then a random one. The world save records it. `Seed` replicates. The generator is always relevant, so every player gets the seed wherever they are, including late joiners. |
| Every machine | Builds the terrain field from the seed. It generates visible terrain within **Generation Radius** of its own players, with far chunks past **Detail Radius** (see Far chunks). It also generates hidden, collision-only terrain within **Collision Radius** of every vehicle, because every machine simulates vehicle physics. |
| Server | Also keeps hidden, collision-only terrain within **Collision Radius** of every other player, because it runs their movement. A player without a pawn who is spectating, as in `raf.Debug.Noclip`, counts at the view their client reports, so there's ground wherever they take a character back. |

Both radii reach in every direction, up and down as far as across. A vehicle far above the seafloor has no terrain around it, and needs none.

Nothing about chunks replicates. Each machine builds its own, and they come out identical because everything depends only on the seed, the settings and the position:
- The noise is Raf's own (`RafTerrainNoise.h`): seeded, hash-based and in double precision. `FMath::PerlinNoise2D/3D` works in float, can't be seeded and repeats every 256 units.
- Each chunk is built on one thread, so the order of its triangles never depends on timing.
- No GPU work.
- **Chunk Size** and **Cell Size** are whole centimeters, so every sample position is exact.
- Every machine runs the same build: the same platform and target type. On Windows (MSVC) the editor compiles with precise floating point and Game targets, such as packaged games, with fast floating point, so the editor and a packaged Windows game can build slightly different terrain. On the Mac both are precise. Math library calls, such as the `acos` behind the paint's slope, may also differ between the Mac and Windows.

The settings, Chunk Size and Cell Size must be the same on every machine. The radii and budgets may differ, since they only decide which chunks exist. Only the seed replicates, so nothing checks the rest for you: each machine logs `terrain recipe <hash>` when it starts generating (see Layers), and the hashes must match.

### Layers

Generation is moving to layers, one phase at a time (see Plan: generation by layers). A layer is one kind of generated data, built in pieces by key. Each piece is a pure function of the seed, the settings and earlier layers, and never changes once built. The stages of a layer are the ordered steps that build one piece.
- **Where they live.** Each layer belongs to the part of the field that uses it (the caves hold the cave sites, cells and graph), and the field lists them, earliest first (`FRafTerrainField::GetLayers`). So a new seed gets new layers, and builds still running on the old field keep its layers until they finish.
- **The cache** (`TRafLayerCache`). Whatever needs a piece builds it, on any thread, and the layer keeps it for the next reader. The lock is never held while building, and a piece is built once: a thread that needs a piece another thread is building waits for it. That can't deadlock, because a build reads only earlier layers, never its own. Each piece reports the memory it takes, and past the layer's limit (32 MB for each layer so far) the cache is emptied, which costs only time; the old pieces are freed after the lock is released.
- **Cave sites** (`FRafCaveSites`), the first layer: the Voronoi cell points, in tiles of 4 × 4 × 4 cells (2.3 × 2.3 × 1.2 km with `BP_WorldGenerator`'s cells, about 2 KB each). A tile runs three stages: Lattice places each cell's point, Spacing marks the points that give way to a neighbour's, and Hollow tags the hollow cells. Spacing reads the neighbours' raw points, never which of them were kept, so a tile needs nothing from the tiles around it. A point that gives way stays in its tile, marked. The cave cells read them in windows of tiles, and the tools by radius (`GetSitesWithin`) or nearest first (`FindNearest`). A player's surroundings take a dozen or so tiles with `BP_WorldGenerator`'s cells, and about 100 with the C++ default 96 m cells; the cache keeps up to 32 MB of them, about 15,000 tiles. A cell's own site is worked out directly (`FRafCaveSites::BuildSite`, the same stages), since taking the cache's lock for one site would cost more than the work.
- **Cave cells** (`FRafCaveCells`): each kept site's exact Voronoi cell, keyed by its lattice cell. Its one stage, Clip, cuts a box around the site with the kept sites around it, nearest first (`FRafVoronoiCell`), in a window of sites that widens until no site outside it can reach the cell: once it holds every site within twice the distance to the cell's farthest vertex. A cell is kept as its neighbours, sorted by ID, and its vertices, each the three neighbours that meet the site there.
  - **Exact.** Exact predicates (`UE::Geometry::ExactPredicates`) on the stored site positions decide which sites meet where. Where five sites lie exactly on one sphere, the tie is broken by the sites' IDs, as if each were nudged by an infinitesimal of its own (Devillers and Teillaud's perturbation, as CGAL does it), so a cell never depends on the order its sites came in. Each vertex is placed by one formula with its four sites in ID order, so every cell that has it gets the same bits, and `raf.World.Verify` checks that the kept cells agree on every vertex they share.
  - **Max Reach.** The cells are those of the Voronoi diagram restricted to Max Reach, twice a lattice cell's diagonal (1.7 km with `BP_WorldGenerator`'s cells): a cell's search stops at sites twice that far, so its vertices up to Max Reach are exact whatever lies beyond. A cell that would reach farther is cut off there and marked truncated. With a point in nearly every lattice cell, no cell comes near it.
- **Cave graph** (`FRafCaveGraph`): the cells' edges, where three cells meet and the tunnels run. A piece is one site's node with the edges it owns, those whose three sites it's the lowest of by ID, so each edge has one owner and comes from one cell. Its stages:
  - **Edges** gives each edge its three sites and its two ends, the junctions where a fourth cell meets it, each named by that site (an end past Max Reach is cut there).
  - **Erase edges**, the first stage that modifies, marks an edge erased with the chance **Cave Edge Erase Chance** (0 by default, the user's call), from a hash of its three sites, so every machine erases the same ones whichever cell or thread works it out. An erased edge stays in the node, marked, so debug views still show it; the caves carve none. Where a junction loses most of its tunnels, the one left ends in a rounded cap, and a few pockets may be cut off from the rest; tapering those dead ends is a later stage.
  - **Tags** counts how many of its three cells are hollow: none for a tunnel through rock, one or two for an edge along a hall's walls, three for one inside a hall.

  The graph lies in the space the caves are looked up in, before the bends (see Terrain shape).
- **Measuring the caves from the graph** (`FRafTerrainCaves::GetDistance`): the distance to the nearest edge not erased, as a capsule, and the hollow cells' faces from the nearest site's true face neighbours, with the band, width, ridges, roof and mouths on top (see Terrain shape). It measures tunnels only up to 64 m beyond their walls (`TunnelCap`), so a value depends on the position alone, not on which edges a box happened to gather. `GatherGraph` finds the edges and faces a box can need, from bounds that hold for every point in it: the bends move a point at most `NoiseBound` (1.04) times Cave Meander of a cell, since the noise's largest value is about 1.036. `FilterGraph` gives a smaller box inside it its share without reading the layers, so a chunk reads the caches once and each block of its grid weighs only the edges near it. Each box keeps its edges sorted by a bound on how near they can come, so a lookup stops at the first edge too far to beat the nearest it has found. A point comes out the same to the bit through any of them (`raf.World.TestCaveCells` checks).
- **The recipe** (`FRafWorldRecipe`): everything the terrain is generated from, apart from the biomes: the generator's version, the seed, the terrain settings with whatever contradicts itself corrected, and Chunk Size and Cell Size. The generator makes it when the seed is known and builds the field, and through it every layer, from it. Chunk builds take their layout from the generator's grid, the one the recipe copies Chunk Size and Cell Size from so that its hash covers them; a recipe that comes from anywhere else, such as a save, must set the grid too. Its hash leaves out the seed, which the log shows on its own, and Flat Shading, which only lights the terrain and may differ between machines. It reads the settings by reflection, so a new setting counts without code changes: numbers and enums as their bytes wherever they sit (in structs, containers, optionals, instanced structs and instanced subobjects), names and paths in lower case without PIE's prefix, and editor-only, transient and deprecated properties not at all. `FRafWorldRecipe::GeneratorVersion` goes up whenever code changes the terrain for the same settings and seed.
- **Tools.** `raf.World.Layers` lists what each layer has built and kept, and `raf.World.Verify` builds every kept piece again from scratch and compares, and checks that the kept cave cells agree on their shared vertices. `raf.World.HashArea` builds on a field of its own, so it shares no caches with streaming, and runs the same check on its field's layers when it's done. `raf.World.TestCaveCells` checks the cell clipper on its own, and `raf.World.DebugCaveGraph` draws the graph.

### Terrain shape

The terrain is a density field: positive inside rock, negative in water, and zero on the surface.
- **Ground:** Base Height, plus hills from layered Perlin noise, plus mountain ridges (ridged noise) where a broad mask allows them. Mountain Coverage sets how much of the land that mask covers.
- **Caves** are tunnels along the edges of a 3D Voronoi diagram, and some of its cells hollowed out whole:
  - **Cells.** Space is divided into cells **Cave Cell Size** wide and **Cave Cell Height** tall, each with one point placed at random inside it. A Voronoi cell is the space nearer its point than any other, and an edge is where three cells meet. Flat cells, the default, make most edges level, with shorter shafts between them.
  - **Spacing.** No two points come closer than **Cave Min Point Spacing**, a share of a cell's smaller side (0.7 by default, about 200 m with `BP_WorldGenerator`'s cells). Of two points that would, the one with the lower priority, from a hash, gives way, and its neighbours share out its cell. Without it, neighbouring points can come within a tenth of a cell, and the thin cells between them crowd tunnels together at sharp angles. Each cell decides from its neighbours' points alone, whether those give way or not, so the result doesn't depend on what's been generated.
  - **Tunnels.** A point is inside a tunnel when it's within the tunnel's radius of an edge. Every three cell points have a line of places equally near all three, and the part of that line where no other point is nearer is an edge. The field measures to the nearest edge of the exact cave graph (see Layers), so tunnels join smoothly where they meet. Four tunnels meet at every junction, and the edges form one lattice, unless **Cave Edge Erase Chance** erases some. Until 2026-11-16 the field found each edge among the point's five nearest cell points instead, which came out the same but for 0.00–0.03% of the caves, at hall walls (see the plan's phase 3).
  - **Hollow cells (the user's call).** A cell is hollow with a chance of **Cave Hollow Cell Chance**, 12% by default, from a hash of the cell. All of it is open then, out to its faces: the planes halfway between its point and the points of its solid neighbours.
    - A cell has about 15 neighbours, so most hollow cells touch another, and they merge into bigger halls. With `BP_WorldGenerator`'s cells, one hollow cell is about 580 × 580 × 290 m.
    - The tunnels along its edges become rounded channels in its walls. At each of its corners, one tunnel leads away into the rock unless Cave Edge Erase Chance erases it, so a hollow cell has many ways in.
    - **Cave Hollow Mouth Rounding** blends the tunnels into the walls: a smooth union as wide as the tunnel's radius, by default.
    - The walls bend with the tunnels and carry the ridges of the widest tunnels (Cave Wall Roughness of Cave Max Radius).
    - **Cave Hollow Cell Roof** keeps at least 50 m of rock between a hollow cell and the ground above it, and never less than Cave Min Depth. Where a hollow cell reaches that high, its ceiling follows the ground, and the seafloor above stays whole.
    - The field measures to the faces between the nearest cell point and its true face neighbours of the other kind, from the exact cells. That's exact near the faces, where the surface is.
  - **Bends and width.** Noise displaces the point the cells are looked up at, by up to **Cave Meander** of the cell size (less up and down for flat cells), so tunnels bend. Their radius drifts between **Cave Min Radius** and **Cave Max Radius**. Both change over **Cave Turn Distance**. The bends' reach is a share of the cell size but the turn distance isn't, so scale them together: if the reach (Cave Meander × Cave Cell Size) comes near half the turn distance, the bends fold the tunnels into noise. `BP_WorldGenerator` scaled the turn distance with its cells, to 300 m.
  - **Walls (the user's call).** Sharp ridges roughen the cave walls, and only those: the seafloor keeps its hills and plains. Noise folded at zero has a crease there, which stands out of the wall as a ridge, and a second layer half as wide adds smaller crags. **Cave Wall Roughness** sets how far they stand out at most, as a share of the tunnel's radius: 0.3 by default, up to 6–14 m on `BP_WorldGenerator`'s tunnels. **Cave Wall Ridge Size** sets how wide the largest ones are, 24 m by default. Keep the ridge size a few times Cell Size, or the mesh is too coarse to show them.
  - **Depth.** Caves begin at **Cave Min Depth** below the ground and go down without end. Tunnels narrow to an end over **Cave End Length** where they reach Cave Min Depth, so at a Cave Min Depth of 0, tunnels that reach the ground open onto it as cave mouths.
  - **Off:** untick **Caves** to carve none.
- **Rock** is wherever a point is below the ground and outside every cave. A smooth minimum rounds the edges where tunnels open onto the ground (**Cave Edge Rounding**).
- **Sampling.** Each chunk gathers the part of the cave graph it can need once (`FRafTerrainField::GatherCaveGraph`, see Layers), each block of 8 × 8 × 8 grid points takes its share of that (`FilterCaveGraph`), and `RafTerrainMesher` samples caves on a 2 m grid over the chunk (`FRafTerrainField::CaveGridStep`, 4 m for far chunks) and blends between grid points. With cells at least two grid steps wide, a grid point is worked out only when something reads it: marching cubes reads the points around its cells' corners, about a ninth of the grid with 4 m cells (more when the cells aren't a whole number of steps), and the vertex normals a few around each vertex. With finer cells marching cubes would read nearly every point, so the whole grid is worked out up front, as it always was. The grid is aligned to the world, so neighbouring chunks blend the same points and meet without cracks. Chunks below the ground that no cave comes near come out empty, as solid rock, and chunks inside a hollow cell come out empty too, as open water.

### Chunks

A chunk is a cube, **Chunk Size** on each side (32 m by default, 64 m on `BP_WorldGenerator` and the generator in `Lvl_WorldGenTest`), so the world has no top or bottom.
- **Meshing.** Marching cubes runs at **Cell Size** (4 m) over the chunk. The user coarsened it twice, from 1 m to 2 m and then to 4 m, for a sharper look with about a sixteenth of the triangles: the triangle count grows with the square of how many cells fit in a meter. Most chunks hold only water or only rock and come out empty:
  - A chunk above the ground is all water, whatever the caves do. The ground heights alone show it, so these take a fraction of a millisecond.
  - A chunk below the ground is all rock unless a cave comes near it, which only sampling the caves shows. With a Cell Size of at least two cave grid steps (4 m cells on the 2 m grid), marching cubes reads only the grid points around its cells' corners (about a ninth with 4 m cells, more when the cells aren't a whole number of steps), so it simply runs, and in solid rock it finds no surface. With finer cells its corners would read nearly every grid point anyway, so the whole grid is worked out first, as before, and a chunk no cave comes near skips marching cubes. One inside a hollow cell is all water.
  - Where the surface only grazes a cell's corner, marching cubes leaves slivers with next to no area. Physics leaves them out of the collision, and cooking the collision of a chunk with nothing else logs a warning, so `BuildChunk` leaves them out first, with the same tests. A chunk of only slivers comes out empty.
  - Empty chunks get no component, but the generator keeps track of them until they're out of range, so they aren't built again.
- **Precision.** Vertices are relative to the chunk's corner, so meshes stay precise far from the world origin.
- **Seams.** Neighbouring chunks sample identical points on their shared faces, so they meet without cracks. The vertices' normals come from the density field itself, so smooth shading shows no seams either, and the paint, which reads them, matches across chunks.
- **Flat shading.** With **Flat Shading** on (the default, the user's call), each triangle is lit as one flat face, so the rock shows hard facets and edges. It costs the same as smooth shading, because a Dynamic Mesh Component draws every triangle with its own three vertices either way. The flat normals are only for lighting: the vertices keep the field's smooth ones for the paint.
- **Components.** Each finished chunk becomes a Dynamic Mesh Component attached to the generator. It uses:
  - Static mobility
  - the static draw path
  - the `BlockAll` collision preset, with complex-as-simple collision cooked in the background (far chunks have none, see Far chunks)
  - no navigation and no tangents
- **Names that match on every machine.** Each machine builds its own chunks, so a chunk itself can't be sent over the network. Instead, every machine names a chunk's component after its coordinates, such as `TerrainChunk_12_-3_-1`, and makes it addressable by that name (`SetNetAddressable`).
  - When the server refers to a chunk, for example as the ground under a character or in a position correction, each machine finds its own copy.
  - A machine that hasn't built that chunk yet leaves the reference empty until it has, the same way it treats level objects that aren't loaded. Character movement copes by finding the floor itself.
  - Before a chunk's component is removed, it's renamed, so the chunk can come back under the same name before garbage collection removes the old component.
  - The generator must be placed in the level, so these names stay the same on every machine.
  - Only near chunks have these names, and near chunks reach as far as the smaller of Generation Radius and Detail Radius. Keep that at least the distance at which characters replicate (150 m by default), as it is by default. Otherwise a client may not have built the ground under a character it can see. Distances are measured to the nearest point of each chunk, so a 150 m radius covers the chunk under any character within 150 m.
- **Static.** Chunks never move, so they're absolute ground: character movement doesn't send them with a player's moves, and positions on them need no base. Don't make chunks Movable. As a safety net for other ground made at runtime without names that match on every machine, `ARafCharacter::PreReplication` leaves static ground that can't be referenced out of a character's replicated base.
- **Streaming.** Every **Streaming Interval**, the generator does the following:
  1. Lists its sources: local players, other players on the server, and vehicles (`RafTerrainStreaming::GatherSources`).
  2. Works out the chunks they want and, for local players, which blocks show near chunks and which show far ones (`RafTerrainStreaming::FindWanted`, see Far chunks).
  3. Loads missing chunks within their radii, in every direction and nearest first, **Max Building Chunks** at a time on worker threads (`FRafTerrainChunks::Apply` queues them and `LaunchBuilds` starts them).
  4. Adds up to **Max Chunks Added Per Frame** finished chunks per frame (`FRafTerrainChunks::AddFinished`).
  5. Removes chunks once they're **Unload Margin** past every radius. A chunk that's no longer needed while it's still building is thrown away when its build finishes.

### Far chunks

Past **Detail Radius**, out to Generation Radius, far chunks draw the terrain (the user's call: full detail within 200 m, low detail out to 500 m on `BP_WorldGenerator`). The C++ defaults keep Detail Radius past Generation Radius, so there are none.
- **Size.** A far chunk is `FRafTerrainGrid::FarScale` (2) chunks wide, with cells twice as big (8 m on `BP_WorldGenerator`) and caves sampled on a 4 m grid. It holds as many cells as a near chunk, so it costs about as much to build and draw.
- **Blocks.** The world is divided into blocks the size of a far chunk. A block within Detail Radius of a local player shows all its near chunks, so near chunks reach a little past Detail Radius. The other blocks within Generation Radius show their far chunk. A block turns back to far only once it's **Unload Margin** past Detail Radius, so moving back and forth doesn't swap it.
- **Swapping.** A block keeps showing one side until the other is ready: its far chunk stays until all its near chunks are built, and its near chunks stay until its far chunk is. So no hole opens and nothing shows twice. Only at the start, with nothing shown yet, do near chunks appear one by one.
- **Seams.** Where a far chunk meets near ones, the two surfaces differ a little along the shared face. Far chunks hang skirts one far cell long from their open edges into the rock, against the surface's normals, and these fill the cracks. Elsewhere the rock hides them.
- **Paint.** The paint lives on the vertices (see `Source/Raf/Biomes/README.md`), and the biomes' surface patches are 6–15 m wide. Painted every 8 m, they showed as bigger blotches than on near chunks. So far chunks split each triangle into four at its edges' midpoints before painting, which keeps the shape and the 8 m facets but paints every 4 m, like near chunks (`FRafTerrainChunkLayout::PaintCellSize`).
- **No collision, no names.** Local players are always on their own near chunks, and characters a client can see are within 150 m, so nothing stands on far chunks or needs them on the network. They skip collision and its cooking, and their components, `TerrainFarChunk_X_Y_Z`, aren't addressable.
- **Hidden collision.** Collision-only terrain around vehicles and other players is always near chunks. Inside a block that shows its far chunk, they stay hidden.

### Collision

`BlockAll` (object type WorldStatic) blocks characters, vehicle hulls (the Vehicle object type), item drops, and the Visibility, Camera and Interaction channels. Boarding and interaction volumes ignore WorldStatic. A chunk gets its collision a few frames after it appears, once its background cook finishes. A new collision preset that should stand on terrain must block WorldStatic.

### Rendering

Runtime meshes can't be Nanite: the engine builds Nanite data only in the editor. Each Dynamic Mesh Component gets Lumen cards from its bounds and takes part in hardware ray tracing. Generation cost grows with the cube of the radius: twice the radius means about eight times the chunks.

The number of chunks costs more than their triangles. Each chunk is a component and at least one draw call, and at 4 m cells most hold only a few hundred triangles. So bigger chunks paid for the first bigger radius: on 2026-11-09, 64 m chunks within 300 m cost the same per frame as 32 m chunks within 150 m (318 against 314 draw calls), where 32 m chunks within 300 m needed 477. A 64 m chunk takes about 20 ms on a worker thread instead of about 4 ms, but there are an eighth as many. Far chunks then carried it to 500 m.

Building got three to five times faster on 2026-11-14, when the cave grid started working out only the points something reads. Measured with `raf.World.HashArea` on the Mac (16 cores, editor build, Development) in the 128 m chunks `Lvl_WorldGenTest` had then: a chunk with terrain went from about 90 ms on a worker thread (120 ms deep in the caves) to about 20–30 ms (25–35 ms), and a chunk of solid rock below the ground from about 116 ms to about 15–22 ms. Every chunk's mesh, shading and paint hashes stayed the same, at these 4 m cells and, in a temporary test build, at 25 cm, 50 cm and 1, 2, 3, 4.1, 5, 6 and 8 m. Cells finer than two grid steps work the whole grid out up front and blend as before, so they cost what they did; wider cells gain more the wider they are (about 3.7 times at 5 m, and 20 at 8 m).

Measured in single-player PIE on 2026-11-10 (Ryzen 9 9950X, seed 806850508), from 25 m above the seafloor at the world's origin, looking 10° down. The editor caps PIE at 120 frames a second, so frame times are thread and GPU times:

| | 300 m, all near (before) | 500 m, all near | 500 m, far past 200 m (`BP_WorldGenerator`) |
|---|---|---|---|
| Game / render thread | 5.0 / 3.2 ms | 5.0 / 3.2 ms | 5.0 / 3.2 ms |
| GPU | 5.85 ms | 6.0 ms | 6.0 ms |
| Draw calls | 320 | 450 | 351 |
| Triangles drawn | 74k | 146k | 219k |
| GPU memory | baseline | +65 MB | +95 MB |

At the start, `BP_WorldGenerator` built 800 chunks, 352 of them far, in 2.0 s. So on that PC 500 m costs about the same per frame either way. Far chunks save draw calls, collision cooking and build time. They draw more triangles than near chunks would, from the paint split and the skirts, which cost nothing measurable here.

A 2 km jump rebuilds the whole sphere at once. On 2026-11-09, with 300 m and 32 m or 64 m chunks, it gave two or three frames over 16.7 ms, the worst 115–131 ms, while 99% of frames stayed under 10 ms. So the jump itself causes that hitch, not the radius or the chunk size.

With a **Biome Library**, every chunk is painted with the surfaces of its biomes as it's built: UV1 and UV2 name the surface table columns each triangle blends, and vertex color holds their weights. Every chunk shares one instance of **Terrain Material** that has the surface table set. `Source/Raf/Biomes/README.md` explains the paint, the surface table and what the material must read.

## Setting it up

1. **Blueprint.** Create a Blueprint Class with parent **Raf World Generator**, saved as `Content/World/BP_WorldGenerator`. Set **Biome Library** to `DA_BiomeLibrary` and **Terrain Material** to `M_Terrain` (both in `Content/Biomes`; see `Source/Raf/Biomes/README.md`). It also sets the cave sizes in **Terrain** (see Terrain shape), and a **Generation Radius** of 500 m with a **Chunk Size** of 64 m, leaving **Detail Radius** at 200 m (see Far chunks and Rendering). Without a library, any **Terrain Material** works: a world-aligned (triplanar) material suits the mesh, which has normals and UVs in meters but no tangents. Without a material, the engine's default grid material shows.
2. **Test level.** File > New Level > Basic. Delete the floor and save the level as `Content/World/Lvl_WorldGenTest`.
3. **Generator.** Place `BP_WorldGenerator` anywhere. It never moves, and it generates in world coordinates.
4. **Vehicle and spawn.** Place `BP_GreyboxVehicle` clear of the ground but well within Generation Radius of it, so the terrain shows from inside, and move the Player Start inside it.
5. **Fog.** The terrain's edge is Generation Radius away in every direction, so the fog must hide it looking up and down as well as across. On the Exponential Height Fog, set **Fog Height Falloff** to its minimum (0.001), which makes the fog even at every height, and raise **Fog Density** until the edge fades out. `Lvl_WorldGenTest` uses 0.15 for its 500 m radius, which fogs 45% at 83 m, 76% at 200 m, where far chunks begin, and 97% at 500 m. Halving the density doubles how far players see, so scale it with the radius: 0.5 suits 150 m and 0.25 suits 300 m. There's no sky for the fog to take its color from (see Lighting), so **Fog Inscattering Luminance** sets it: a dark teal, (0.008, 0.022, 0.026) in `Lvl_WorldGenTest`, so the edge fades into dark water. Keep it near the brightness of lit rock, or the water glows like daylight.
6. **Lighting (the user's call): no sun.** The world is underwater, so the level has no Directional Light, Sky Atmosphere or Volumetric Cloud. A Sky Light gives every surface a faint, even fill instead:
   - **Source Type** Specified Cubemap with `/Engine/EngineResources/GrayTextureCube` (a uniform grey), and **Real Time Capture** off. **Light Color** then sets the tint and **Intensity** the brightness. `Lvl_WorldGenTest` uses a dark blue-green (0.27, 0.63, 0.67) at 0.5, the user's "dim, shapes readable".
   - On the unbound Post Process Volume, Lumen Global Illumination > **Skylight Leaking** 1 lets that fill reach caves and the vehicle's inside, which Lumen would otherwise shadow.
   - Exposure is fixed project-wide (`r.DefaultFeature.AutoExposure=False` in `Config/DefaultEngine.ini`), so darkness stays dark. A Post Process Volume that overrides exposure would undo that.
   - Lamps, such as the vehicle's point lights, are what bring color and contrast back.
   - The template's sky dome (`SM_SkySphere`) is still placed, but the fog hides it completely.
7. **No Kill Z.** In World Settings > World (advanced), untick **Enable World Bounds Checks**. The caves go down without end, but by default a level destroys any actor below its Kill Z, about 10.5 km down (-1,048,575 cm), and pushes spectators back up. A vehicle lost that way would stay destroyed in the world save. With the checks off, nothing is destroyed for its height, and something that falls through missing terrain keeps falling instead. `Lvl_WorldGenTest` has them off; other levels keep the engine's default.

Tune the terrain in the generator's **Terrain** settings, and the radii and budgets under **World > Generation**. Change them between plays, not during play.

## Testing

In PIE with Net Mode "Play As Listen Server" and 2 players, in `Lvl_WorldGenTest`:
- `LogRaf` shows the host's `world seed N (random)` and the client's `received world seed N`, and with far chunks the sizes and radii of both levels. Each machine then logs `the terrain around the players is ready`, with the chunk count, how many are far, and the average build times of the chunks with terrain and of the empty ones.
- Lighting: away from lamps, nearby rock is dimly visible in dark teal, with no sun shading, and fades into dark teal water farther off. Rock in caves and under overhangs is dim too, but never pitch black. Both windows look the same.
- `raf.World.Debug 1` draws this machine's chunks with terrain: green shown, cyan far, blue collision only, yellow building. Open water has none. It also lists the counts and build times on screen. Run it in each window with `raf.Debug.ExecOn 0 …` and `raf.Debug.ExecOn 1 …`. The host shows blue chunks around the client.
- Far chunks: past about 200 m the terrain shows bigger facets, but the same surfaces in patterns of the same size, with no cracks where near and far chunks meet. Swimming or driving a few hundred meters swaps blocks between near and far chunks without holes or flicker. A client 150 m from the host stands on near chunks in both windows.
- `raf.World.DebugCaves 1` draws orange points just inside the cave walls within 150 m of the view, in every direction, so the tunnels and hollow cells show through the rock as outlines. Dive with `raf.Debug.Noclip` to follow them down. Both windows draw the same caves.
- A hollow cell is a hall hundreds of meters wide, its ceiling at least 50 m under the seafloor. Tunnels open into it through rounded mouths at its corners and run as channels along its edges. The seafloor above it is whole, and both windows show the same hall.
- Cave walls show sharp ridges and flat facets, and the seafloor shows flat facets without ridges, the same in both windows. To compare, untick **Flat Shading** on `BP_WorldGenerator` between plays for smooth shading, or set **Cave Wall Roughness** to 0 for smooth walls.
- `raf.World.ChunkHash X Y [Z] [far]` builds the chunk at that position from scratch (without Z, the one the ground passes through; with `far`, the far chunk there) and logs the hashes of its mesh and its shading, and with a Biome Library of its paint. Run it with the same position on both machines, for example `raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000 -20000` and then instance 1. Equal hashes mean both machines build, shade and paint the same terrain there.
- `raf.World.HashArea [Radius [X Y [Z]]] [seed=N] [chunk=cm]` builds every near and far chunk within a radius of a point from scratch and logs one hash of all their meshes (positions and triangles), one of their shading (normals and UV0) and one of their paint, with build times. Run it with the same position on both machines (`raf.Debug.ExecOn 0 raf.World.HashArea 30000 0 0`, then instance 1): equal hashes mean both build the same terrain there. With the world's seed it also checks the meshes of the chunks each machine already has against fresh builds, and says whether they match; after a Live Coding patch, chunks built before it can differ. After changing the terrain code, the hash baselines below must still come out. `chunk=` builds near chunks of another width than the generator's Chunk Size, as in a level that sets it so.
- `LogRaf` shows `terrain recipe <hash>` from each machine when it starts generating, with the same hash on both; a different one means their terrain settings, Chunk Size or Cell Size differ.
- `raf.World.Layers` in each window lists each layer's kept pieces, builds, cache reads and waits, and what's particular to its pieces, and `raf.World.Verify` says every kept piece matches a fresh build and that the kept cave cells agree on their shared vertices; a disagreement is reported apart, as a bug in the clipper or its search. Chunk builds fill the cave cells and graph, so both windows keep some once their terrain is ready. `raf.World.HashArea` also checks its own layers when it's done.
- `raf.World.DebugCaveGraph 1` draws the exact cave graph within 600 m through the rock, where the caves look it up: orange edges through rock, yellow along hall walls, cyan inside halls, dark grey where erased, magenta junctions, and white sites (blue when hollow, grey when they gave way). `raf.World.DebugCaveGraph 2` bends it back into the world, where its edges run along the middle of the tunnels that `raf.World.DebugCaves` outlines (the bend back is found by a few rounds of search, so it's close rather than exact). The graph goes on above the ground, where it carves nothing. Both windows draw the same graph.
- `raf.World.TestCaveCells` checks the cell clipper on lattices where every vertex is a tie, on coarse jitter where ties come by chance, and on jittered sites like the caves, then checks that a point's cave distance comes out the same to the bit whichever box its graph was gathered or filtered for: every case passes.
- **Cave Edge Erase Chance** on `BP_WorldGenerator`'s Terrain (try 0.25) thins the tunnels: with `raf.World.DebugCaveGraph 2` on, erased edges turn dark grey and their tunnels are gone, and a tunnel left alone at a junction ends in a rounded cap. Both windows erase the same tunnels.
- `LogPhysics` shows no `UBodySetup::GetCookInfo: Triangle data … invalid` warnings. Each came from a chunk that held only slivers, which now comes out empty (see Chunks), so `raf.World.ChunkHash` there reports 0 vertices on both machines.
- `raf.World.Seed 12345` before starting PIE gives every new world that seed. PIE continues the map's saved world by default, which keeps its own seed, so to try a seed, untick Editor Preferences > General > Raf Save > Save In PIE or delete `Saved/SaveGames/Worlds/PIE_Lvl_WorldGenTest`.

### Hash baselines

`raf.World.HashArea` gave these on 2026-11-16 on the Mac's editor build (Development), with phase 4's caves (generator version 2) and the generator placed in `Lvl_WorldGenTest`: terrain recipe 9BC4ABD0, 128 m chunks with 4 m cells, `DA_BiomeLibrary`. The commands give `chunk=12800`, which pins the chunk size the baselines have always used, since the level's generator has used `BP_WorldGenerator`'s 64 m since 2026-11-15 (see the top). Before phase 4 (generator version 1, recipe 277C6D5A) the same commands gave BCE26231 / C843F1BB / C0333986, 45256B8E / BD78E98F / F4B42532, E6FEC1D5 / 809DED47 / 92EDF47A and 4DBF5DC8 / DDC49379 / AC152F3B. A change to a terrain setting, Chunk Size, Cell Size or a biome asset changes them, so record them again after one. Unticking Flat Shading changes only the shading hash, and not the recipe. Compare only builds of one kind: the Windows editor and packaged games haven't been compared with these yet. On another build, run these commands there before a change and compare after.

| Command | Near chunks (with terrain) | Far chunks (with terrain) | Mesh hash | Shading hash | Paint hash |
|---|---|---|---|---|---|
| `raf.World.HashArea 50000 0 0 seed=526522012 chunk=12800` | 408 (189) | 64 (48) | 2EC87855 | 7EBE545B | 7ECF5D7A |
| `raf.World.HashArea 30000 -237000 -411000 -60000 seed=526522012 chunk=12800` | 117 (87) | 27 (26) | AE270600 | 1ED7760D | CE740769 |
| `raf.World.HashArea 30000 523000 187000 seed=526522012 chunk=12800` | 121 (80) | 28 (23) | FB7F4B23 | 2E859B8D | 30A56483 |
| `raf.World.HashArea 30000 -91000 64000 seed=806850508 chunk=12800` | 134 (68) | 27 (20) | 33EC3F08 | 1ED6FEEA | 9075A211 |

The mesh hash covers vertex positions (to a tenth of a millimeter) and triangles, the shading hash the vertex normals and the normals the triangles are lit with (to a ten-thousandth) and UV0 (to a tenth of a millimeter), and the paint hash the paint's surface columns and 8-bit weights. The code from before the cave grid change (2026-11-14) gives the same shading hashes as version 1, listed above the table.

Seed 526522012 is the PIE world's (`PIE_Lvl_WorldGenTest`). The second area lies 600 m under the seafloor at negative coordinates, through tunnels and solid rock; the others take in the seafloor.

**Without opening the editor.** The game can run headless and quit once the commands are done. It writes nothing to the project's Saved folder or to world saves: with no world chosen it doesn't save, and `-UserDir` sends its files to a folder of your choosing. With the editor target built, on the Mac:

```
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" <project folder>/Raf.uproject /Game/World/Lvl_WorldGenTest -game -nullrhi -nosound -nosteam -unattended -nosplash -UserDir=<scratch folder>/ -abslog=<scratch folder>/hash.log -ExecCmds="raf.World.HashArea 50000 0 0 seed=526522012 chunk=12800, raf.World.HashArea 30000 -237000 -411000 -60000 seed=526522012 chunk=12800, quit"
```

It starts in about 10 s; the results are in the log and the chunk lists under `<scratch folder>/Saved/WorldHashes`. On Windows, `UnrealEditor.exe` in `Engine\Binaries\Win64` takes the same arguments.

## Plan: generation by layers

The user asked on 2026-11-12 for generation that runs by stages or layers, each one modifying the data the world is built from, working at different distances, and reading what earlier ones made. The design below was worked out against the code and against layered generators elsewhere (LayerProcGen, Minecraft's chunk statuses, PCG, Voxel Plugin), and the user started it on 2026-11-14. Phases 0 to 4 are built.
- **Layers** are kinds of generated data: the megastructure plan, the ground, cave sites, cave cells, the cave graph and terrain chunks. Each has its own grid, key and distance. Its pieces never change once built, and each is a pure function of the seed, the settings and earlier layers, so every machine gets the same bits whatever the order.
- **Stages** are the ordered steps inside a layer that create or rewrite the piece being built. The user's examples are stages: placing the Voronoi points, freeing space for a megastructure, making the edges that become tunnels, erasing edges, meshing, and placing resources on the mesh.
- **Rules.** A stage writes only the piece being built, never a neighbour's: gather, never scatter. Modifying stages mark what they remove (cleared, erased) instead of deleting it, so later layers and debug views still see it. Stages of one layer run together, at its distance; a step that needs a distance of its own, or whose result other pieces must read, becomes a layer of its own.
- **Distances.** The lower layers are cheap data, built once and shared by every chunk that needs them. Terrain to 500 m needs the cave graph to about 1.2 km and the cave sites to about 3 km. A map, sonar or navigation can ask for the graph farther out without meshing anything.

| Layer | Stages, in order |
|---|---|
| Megastructure plan | Place, Spacing |
| Cave sites | Lattice, Spacing, Clear for megastructures, Hollow tags |
| Cave cells | Clip: each site's exact Voronoi cell, decided by exact predicates so every machine agrees |
| Cave graph | Edges, Erase edges, Spokes to megastructures, Taper dead ends, Tags |
| Terrain chunk | Ground, Cave field, Megastructure stamps, Mesh, Finish, Paint, Resources |

Phases, each verified against the hash baselines where the terrain should stay the same:
0. `raf.World.HashArea` and the baselines. Built.
1. The cave grid worked out only where it's read. Built; terrain unchanged.
2. The recipe (one snapshot of what the terrain field and its layers are built from, with the chunk and cell sizes its hash covers), the layer cache and verify tools, with cave sites as the first layer. Built; terrain unchanged (see Layers).
3. Cave cells and the cave graph as data, with a debug view, and the old and new cave shapes measured against each other. Built; terrain unchanged (see Layers). `raf.World.CompareCaves` (2026-11-16, Mac editor build; removed in phase 4 with the old distance) sampled 300 m cubes every 4 m around the four baseline areas, and a 600 m cube 600 m under the seafloor. The caves the terrain carves from the five nearest cell points came out all but identical to the exact graph's:
   - The two disagree on cave or rock at 0.00% to 0.03% of the samples either puts inside the caves: 0.00% to 0.01% where tunnels decide, 0.00% to 0.03% where halls do.
   - Nearly all of that lies on hall walls: within 1 m of one, 0.3% to 1.2% of samples flip, and the distances differ by up to 5 m. Within 1 m of a tunnel wall, under 0.05% do.
   - The median difference is 0 m in every bin. Differences of tens of meters come only 16 to 64 m from the exact graph's walls, and even there cave or rock hardly ever flips.
   - The graph's distance was cheaper: 0.2 us a sample against 0.35 us. Gathering a block of 512 samples took it about 5 us against 0.5 us for the old way's points, with the layers built, so a block cost it about 110 us in all against 180 us. A cell took about 0.04 ms to build, and a graph node a tenth of that, so a 300 m cube needed about 2 ms of building.
4. Terrain from the graph, and edge erasing, the first modifying stage. Built (2026-11-16): the user accepted the change after phase 3's numbers, and chose to erase no edges by default. Generator version 2. Chunks now gather the graph once and filter it per block of their cave grid, and building them got about a third faster (128 m chunks with terrain: 12–16 ms, from 17–23 ms, on the Mac). In the four baseline areas, 3 to 16 of the chunks with terrain changed, and their triangle counts by at most 0.012%. Saved worlds keep only their seed, so their caves changed the same way; the old distance and `raf.World.CompareCaves` are gone.
5. Megastructures, and an editable list of optional stages on the generator.
6. Resources, with harvest state owned by the server, and the save.

The chunk streamer (its queue, the near and far swap, the component names) stays as it is throughout. Still for the user to decide: which visible result comes after the graph (megastructures or resources), how much edge erasing to use and whether dead ends taper, what megastructures are, and whether a settings hash may replicate beside the seed.

## Not done yet

- **Seeds in the UI:** a seed field for new worlds. Saved worlds keep their seed already (`Source/Raf/Save`), but not yet the terrain settings they were made with.
- **Holding players until the ground exists.** The world save holds the players and drops it restores until their ground has collision. A new player who spawns or joins far from generated terrain, or moves faster than chunks build, can still fall before their ground has collision.
- **Ground under item drops nobody is near.** The server keeps ground only around players and vehicles, so a drop left farther away falls when its chunk unloads, and with no Kill Z (see Setting it up) it keeps falling. Far chunks have no collision, so for this, ground ends at Detail Radius.
- **More levels of detail.** Far chunks are the only coarser level. Seeing well past 500 m cheaply would take a third ring, with 16 m cells, which blocks extend to: a block of far chunks would show either them or one coarser chunk.
- **Scattered detail:** rocks, plants and ruins, for example with PCG runtime generation placing prebuilt Nanite meshes on the terrain.
- **The realistic terrain material and water** that changes with depth: the next phases of `Source/Raf/Biomes`.
- **AI navigation on terrain:** chunks don't affect navigation.
- **Small cave cells.** The reach the caves are measured to, 64 m past the tunnels' walls, doesn't shrink with Cave Cell Size. So with cells much smaller than `BP_WorldGenerator`'s 576 m, a chunk's gather reads many more cave cells and graph nodes (by an estimate from the 2026-11-16 review, about 500 instead of 40 with the C++ default 96 m cells), and well below 100 m their caches could outgrow their 32 MB around a player. Each lookup stays cheap, since it stops at the edges nearest it. Working the reach out from the settings would fix it, with new hash baselines.
