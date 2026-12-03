# Plan: biomes as a layer

The user asked on 2026-12-03 for the biomes to be one of the generation layers, not a system of their own. Revised the same day after a review. Step 1 is built; step 2 is planned.

What a layer means here: the biomes join generation the way the ground does. The recipe holds them, the field hands them out, and the terrain chunk's Paint stage writes them onto the mesh. They keep no pieces, since every value is worked out per point, so `raf.World.Layers` and `raf.World.Verify` have nothing of theirs to list.

What's wrong today:
- **Biomes is its own system:** a folder (`Source/Raf/Biomes`), README, rules file, `AGENTS.md` line, `raf.Biomes.*` and `Content/Biomes`.
- **The log compares only the counts of two machines' biomes:** the recipe leaves them out, so its hash in the log says nothing about them, and `raf.World.HashArea` names the library, not what's in it.
- **The biomes sit beside generation:** the generator compiles the library apart from the recipe, and chunk builds take the biomes as a second input next to the field.
- **The ground-corner math exists twice,** in `RafTerrainPainter::PaintChunk` and `FRafBiomeField::MakePoint`, kept in step by hand.

Two steps, one PR each:
1. **Move into World,** with no change in behavior. Built.
   - The 15 source files of `Source/Raf/Biomes` move to `Source/Raf/World`, in a commit of renames only, and `Raf/Biomes` leaves `PublicIncludePaths`.
   - The Biomes README moves beside them as `Source/Raf/World/Biomes.md`, and the World README links it from Files and Layers.
   - `.claude/rules/Biomes.md` merges into `World.md`, whose `paths` lose their three Biomes entries. In `AGENTS.md` the Biomes line merges into World's, which keeps "anything that depends on depth or biome".
   - The paths change in the World README, in `ConsoleCommands.md`, whose Biomes section moves under World, and in the comment in `RafWorldGenerator.h`. The Water README's "Biomes phase 3" gets new words.
   - Every reflected name stays (`URafBiomeSubsystem`, `URafBiomeLibrary`, `BiomeLibrary`, the Biomes category), so there are no redirects and nothing to re-save.
2. **Make it a layer.**
   - **Recipe.** `FRafWorldRecipe` holds the library compiled for its seed (`FRafBiomeField`, as it is) and a biome hash beside the terrain's, which stays as it is. The biome hash reads the library, and each biome and surface asset it names, by reflection as the terrain settings are read: without the seed, and without text, since display names are for players and get localized. Both hashes take in the generator version, and the log shows both. The assets the Blueprint API returns (`FRafBiomeAssets`) still go from the compile to `URafBiomeSubsystem`, not into the recipe.
   - **Field.** `FRafTerrainField` keeps the recipe's biomes and hands them out (`GetBiomes`). Like the ground, they aren't in `GetLayers`.
   - **Ground corners.** One function fills the ground heights and ground shapes of a block of cell grid corners. `PaintChunk` asks for the chunk's and `MakePoint` for the four around a point, so the second copy goes. The painter's blend between corners stays as it is, to the bit.
   - **Paint** is the terrain chunk's last stage. `FRafTerrainChunkContext::Biomes` and the `Biomes` parameter of `BuildChunk` and `PaintChunk` go, and the painter reads the field's biomes.
   - **Generator.** `FRafTerrainSurfaces` keeps the surface table, the material instance and the view, and no longer compiles the library. `RebuildBiomes` makes a new recipe from the playing one, with the same terrain and grid and the library compiled again, and a new field from it, then repaints. It never reads the generator's Terrain property again. The cave caches refill as they're read.
   - **Tools.** `raf.World.HashArea` makes its recipe with the library and logs both hashes. Whether it compares the world's chunks still goes by the terrain hash alone. `raf.World.TestCaveCells` makes its recipes without biomes.
   - **Docs.** The World README's Layers (the biomes beside the ground, and the recipe's text), its phases (biomes become phase 6, resources 7) and its baselines (the biome hash), `Biomes.md`, and the rules. Paint is the one stage that runs again, for a debug view or rebuilt biomes. This file goes.

What stays the same:
- **Terrain and paint, to the bit:** the five baseline areas keep their mesh, shading and paint hashes, the terrain recipe stays D455249D, and the generator version stays 4.
- **Multiplayer:** only the seed replicates, every machine compiles the biomes from it, and late joiners get the seed as now.
- **The Blueprint API and the asset classes,** and what a query costs: plain math, no lock.

Verifying each step:
- The `RafEditor` build, with the editor closed.
- The hash baselines, headless, before and after: all five areas, so the README's command with the third and fourth added. For step 1 that and the build are all; the log's `biomes from DA_BiomeLibrary` line shows the assets loaded.
- Step 2, while developing: with the old `MakePoint` kept beside the new one, a temporary check that both give the same bits at every vertex the five areas paint. It goes before the commit.
- Step 2, Play As Listen Server with 2 players in `Lvl_WorldGenTest`: both log the same terrain recipe and biome hash, the `raf.World.BiomeView` views match, and `raf.World.DebugBiomes 1` shows the same values at the same place. After a surface's color edit, `raf.World.RebuildBiomes` on each machine shows it, `raf.World.Verify` passes, and `raf.World.HashArea` still finds this machine's chunks matching fresh builds. The paint stays put aboard a moving `BP_GreyboxVehicle`.

The user decided on 2026-12-03:
- **Console names:** renamed to `raf.World.BiomeView`, `raf.World.DebugBiomes` and `raf.World.RebuildBiomes` in step 1, as a commit of its own.
- **`Content/Biomes`:** moves to `Content/World/Biomes` through Unreal MCP as a third step, after step 2.

Still for the user to decide: **the Biomes README,** its own file in World as step 1 left it, or merged into the World README, which is 71 KB already.

Not in the plan:
- **Biome data in pieces:** the maps worked out on a grid, for the painter (the Biomes README's Speed), resources, scatter or a map to read at their own distance. It changes the paint hashes, so it waits until something needs it, and then it's a layer of its own in `GetLayers`.
- **Lower-casing the asset names that seed the patches,** as the recipe does with names. It would move the patches.
