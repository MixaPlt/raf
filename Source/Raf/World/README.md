# World

The terrain players swim over. It's generated at runtime from a seed, with hills, mountains and caves carved by Perlin worms. Every machine builds the same terrain from the seed the server picks, so the seed is the only thing that replicates. These are the user's design decisions:
- every new world gets its own seed, and a saved world keeps it (see `Source/Raf/Save`)
- the world is endless
- the terrain is static: nothing digs into it or builds onto it
- there's no distant terrain: the world ends at the generation radius, and fog hides the edge

## Files

| File | What it is |
|---|---|
| `RafWorldGenerator` | `ARafWorldGenerator`, the actor placed in a level as `BP_WorldGenerator`. It holds the settings and the replicated seed, works out which chunks this machine needs, starts their builds and adds the finished ones as components. With a **Biome Library**, it also compiles the biomes, makes the surface table and the terrain material instance, and repaints chunks. |
| `RafTerrainField` | `FRafTerrainSettings` (the tunables) and `FRafTerrainField`, the terrain's shape as a density field: seeded noise for the ground, Perlin worms for the caves. |
| `RafTerrainNoise.h` | Raf's seeded noise in double precision, shared by the terrain and the biomes. Changing it changes every world, saved ones included. |
| `RafTerrainMesher` | `RafTerrainMesher::BuildChunk`, which meshes one chunk with the engine's marching cubes (`FMarchingCubes` in GeometryCore) on a worker thread, and `PaintChunk`, which paints a chunk with its biomes' surfaces (see `Source/Raf/Biomes/README.md`). |
| `RafWorldDebug` | The `raf.World.ChunkHash` console command. Not in shipping builds. |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Picks the seed at play start: the saved world's seed when the world save loaded one (`URafSaveSubsystem::GetSavedSeed`), else `raf.World.Seed` if set, then the generator's **Fixed Seed**, then a random one. The world save records it. `Seed` replicates. The generator is always relevant, so every player gets the seed wherever they are, including late joiners. |
| Every machine | Builds the terrain field from the seed. It generates visible terrain within **Generation Radius** of its own players. It also generates hidden, collision-only terrain within **Collision Radius** of every vehicle, because every machine simulates vehicle physics. |
| Server | Also keeps hidden, collision-only terrain within **Collision Radius** of every other player, because it runs their movement. A player without a pawn who is spectating, as in `raf.Debug.Noclip`, counts at the view their client reports, so there's ground wherever they take a character back. |

Nothing about chunks replicates. Each machine builds its own, and they come out identical because everything depends only on the seed, the settings and the position:
- The noise is Raf's own (`RafTerrainNoise.h`): seeded, hash-based and in double precision. `FMath::PerlinNoise2D/3D` works in float, can't be seeded and repeats every 256 units.
- Each chunk is built on one thread, so the order of its triangles never depends on timing.
- No GPU work.
- **Chunk Size** and **Cell Size** are whole centimeters, so every sample position is exact.

The settings, Chunk Size and Cell Size must be the same on every machine. The radii and budgets may differ, since they only decide which chunks exist.

### Terrain shape

The terrain is a density field: positive inside rock, negative in air, and zero on the surface.
- **Ground:** Base Height, plus hills from layered Perlin noise, plus mountain ridges (ridged noise) where a broad mask allows them. Mountain Coverage sets how much of the land that mask covers.
- **Caves:** each square of Cave Region Size starts about Caves Per Region worms, each at a random depth under the ground. A worm advances in straight segments. Noise along its length steers its heading and slope, and its radius swells and narrows. It narrows to a point at both ends. Worms that rise through the ground make cave mouths.
- **Rock** is wherever a point is below the ground and outside every tunnel. A smooth minimum rounds the edges where tunnels meet the ground or each other (Cave Edge Rounding).

### Chunks

A chunk is a square column, **Chunk Size** wide (32 m by default), from its deepest tunnel to its highest peak.
- **Meshing.** Marching cubes runs at **Cell Size** (1 m) on Chunk Size cubes. Cubes that hold only air or only rock are skipped.
- **Precision.** Vertices are relative to the chunk's corner, so meshes stay precise far from the world origin.
- **Seams.** Neighbouring chunks sample identical points on their shared faces, and normals come from the density field itself. So chunks meet without cracks or shading seams.
- **Components.** Each finished chunk becomes a Dynamic Mesh Component attached to the generator. It uses:
  - Static mobility
  - the static draw path
  - the `BlockAll` collision preset, with complex-as-simple collision cooked in the background
  - no navigation and no tangents
- **Names that match on every machine.** Each machine builds its own chunks, so a chunk itself can't be sent over the network. Instead, every machine names a chunk's component after its coordinates, such as `TerrainChunk_12_-3`, and makes it addressable by that name (`SetNetAddressable`).
  - When the server refers to a chunk, for example as the ground under a character or in a position correction, each machine finds its own copy.
  - A machine that hasn't built that chunk yet leaves the reference empty until it has, the same way it treats level objects that aren't loaded. Character movement copes by finding the floor itself.
  - Before a chunk's component is removed, it's renamed, so the chunk can come back under the same name before garbage collection removes the old component.
  - The generator must be placed in the level, so these names stay the same on every machine.
  - Keep Generation Radius above the distance at which characters replicate (150 m by default). Otherwise a client may not have built the ground under a character it can see.
- **Static.** Chunks never move, so they're absolute ground: character movement doesn't send them with a player's moves, and positions on them need no base. Don't make chunks Movable. As a safety net for other ground made at runtime without names that match on every machine, `ARafCharacter::PreReplication` leaves static ground that can't be referenced out of a character's replicated base.
- **Streaming.** Every **Streaming Interval**, the generator does the following:
  1. Lists its sources: local players, other players on the server, and vehicles.
  2. Loads missing chunks within their radii, nearest first, **Max Building Chunks** at a time on worker threads.
  3. Adds up to **Max Chunks Added Per Frame** finished chunks per frame.
  4. Removes chunks once they're **Unload Margin** past every radius. A chunk that's no longer needed while it's still building is thrown away when its build finishes.

### Collision

`BlockAll` (object type WorldStatic) blocks characters, vehicle hulls (the Vehicle object type), item drops, and the Visibility, Camera and Interaction channels. Boarding and interaction volumes ignore WorldStatic. A chunk gets its collision a few frames after it appears, once its background cook finishes. A new collision preset that should stand on terrain must block WorldStatic.

### Rendering

Runtime meshes can't be Nanite: the engine builds Nanite data only in the editor. Each Dynamic Mesh Component gets Lumen cards from its bounds and takes part in hardware ray tracing. Draw cost grows with Generation Radius, because chunks have a single level of detail.

With a **Biome Library**, every chunk is painted with the surfaces of its biomes as it's built: UV1 and UV2 name the surface table columns each triangle blends, and vertex color holds their weights. Every chunk shares one instance of **Terrain Material** that has the surface table set. `Source/Raf/Biomes/README.md` explains the paint, the surface table and what the material must read.

## Setting it up

1. **Blueprint.** Create a Blueprint Class with parent **Raf World Generator**, saved as `Content/World/BP_WorldGenerator`. Set **Biome Library** to `DA_BiomeLibrary` and **Terrain Material** to `M_Terrain` (both in `Content/Biomes`; see `Source/Raf/Biomes/README.md`). Without a library, any **Terrain Material** works: a world-aligned (triplanar) material suits the mesh, which has normals and UVs in meters but no tangents. Without a material, the engine's default grid material shows.
2. **Test level.** File > New Level > Basic. Delete the floor and save the level as `Content/World/Lvl_WorldGenTest`.
3. **Generator.** Place `BP_WorldGenerator` anywhere. It never moves, and it generates in world coordinates.
4. **Vehicle and spawn.** Place `BP_GreyboxVehicle` about 300 m up (Z 30000), clear of the highest mountains, and move the Player Start inside it.
5. **Fog.** Raise the Exponential Height Fog's density until the terrain's edge, Generation Radius away, fades out.

Tune the terrain in the generator's **Terrain** settings, and the radii and budgets under **World > Generation**. Change them between plays, not during play.

## Testing

In PIE with Net Mode "Play As Listen Server" and 2 players, in `Lvl_WorldGenTest`:
- `LogRaf` shows the host's `world seed N (random)` and the client's `received world seed N`. Each machine then logs `the terrain around the players is ready`, with the chunk count and the average build time.
- `raf.World.Debug 1` draws this machine's chunks: green shown, blue collision only, yellow building. It also lists the counts on screen. Run it in each window with `raf.Debug.ExecOn 0 …` and `raf.Debug.ExecOn 1 …`. The host shows blue chunks around the client.
- `raf.World.ChunkHash X Y` builds the chunk at X, Y from scratch and logs its hash, and with a Biome Library its paint hash. Run it with the same X Y on both machines, for example `raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000` and then instance 1. Equal hashes mean both machines build and paint the same terrain there.
- `raf.World.Seed 12345` before starting PIE gives every new world that seed. PIE continues the map's saved world by default, which keeps its own seed, so to try a seed, untick Editor Preferences > General > Raf Save > Save In PIE or delete `Saved/SaveGames/Worlds/PIE_Lvl_WorldGenTest`.

## Not done yet

- **Seeds in the UI:** a seed field for new worlds. Saved worlds keep their seed already (`Source/Raf/Save`), but not yet the terrain settings they were made with.
- **Holding players until the ground exists.** The world save holds the players and drops it restores until their ground has collision. A new player who spawns or joins far from generated terrain, or moves faster than chunks build, can still fall before their ground has collision.
- **Ground under item drops nobody is near.** The server keeps ground only around players and vehicles, so a drop left farther away falls when its chunk unloads.
- **Scattered detail:** rocks, plants and ruins, for example with PCG runtime generation placing prebuilt Nanite meshes on the terrain.
- **The realistic terrain material and water** that changes with depth: the next phases of `Source/Raf/Biomes`.
- **The deep world (the user's call):** large-scale depth in the terrain (shelves, drop-offs, abyssal plains and trenches, about 1–2 km deep), after the biome system. Streaming by 3D distance will matter then, since a vehicle can be far above the seafloor.
- **AI navigation on terrain:** chunks don't affect navigation.
