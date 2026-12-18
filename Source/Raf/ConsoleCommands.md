# Console commands

Every console variable and command Raf defines, plus the engine ones its READMEs use for testing. Each system's README explains when to use them in its test steps; this page lists them all in one place.

## Using them

- **Open the console** with the backtick key (`` ` ``) in a PIE window or a development build. Shipping builds have no console, and the commands, `raf.World.DebugBiomes`, `raf.World.BiomeView`, and the Inventory, Save and Water variables are compiled out of them.
- **Variables** (`raf.<System>.Debug`, `raf.World.DebugCaves`, `raf.World.DebugCaveGraph`, `raf.World.DebugOutposts`, `raf.World.DebugOutpostGrid`, `raf.World.DebugBiomes`, `raf.World.BiomeView` and `raf.World.Seed`) take a value: `raf.Interaction.Debug 1` turns one on, `0` turns it off, and the name alone prints the current value. All of them start off (0).
- **Each PIE window's console acts for that window's player** and that window's world. So a command that reads "this machine" shows what that window's machine has, and one that says "host only" must run in the listen server's window.
- **Drive every window from one console** with `raf.Debug.ExecOn <PIE instance> <command>`: instance 0 is the listen server's window, 1 the first client's, and so on.
- **Where results go.** Commands reply in the console. `raf.World.ChunkHash`, `HashArea`, `TestCaveCells`, `Layers`, `Verify`, `Outposts`, `GoToOutpost`, `TestOutpostState` and `RebuildBiomes`, `raf.Save.Info`, `raf.Water.List`, and `raf.Inventory.ListAll`, `ListDrops` and `PickUpNearest` also write their results to `LogRaf` with `[host]` or `[client]` in front, and `raf.Inventory.List` writes to `LogRaf` naming the machine in its first line, so the results of every window end up in one log (the editor log, which each computer's file in `DevMachines/` locates, or `GetLogEntries` through Unreal MCP). The rest, such as `raf.VehicleParts.List`, reply only in the console, apart from the host-only `raf.Inventory.Give` and `raf.Debug.Noclip`, which log what they did to `LogRaf` without a tag.

## Quick reference

| Name | Kind | Runs on | What it does |
| --- | --- | --- | --- |
| `raf.Debug.ExecOn <instance> <command>` | Command | Editor | Runs a command as another PIE window's player. |
| `raf.Debug.Noclip [player] [speed]` | Command | Host | Turns a player into a spectator that flies through everything, or back. |
| `raf.Grabbing.Debug` | Variable | Server and holder | Draws each held item's pull to its hold point. |
| `raf.Interaction.Debug` | Variable | Local player | Draws the interaction trace. |
| `raf.Inventory.Debug` | Variable | Local player | Lists inventories on screen and labels item drops. |
| `raf.Inventory.List` | Command | Local player | Logs the local player's inventories. |
| `raf.Inventory.ListAll` | Command | Any | Logs every inventory this machine has. |
| `raf.Inventory.Move <from> <slot> <to> <slot> [count]` | Command | Local player | Requests a move. |
| `raf.Inventory.QuickMove <from> <slot>` | Command | Local player | Requests a quick move. |
| `raf.Inventory.Drop <from> <slot> [count]` | Command | Local player | Requests a drop into the world. |
| `raf.Inventory.ListDrops` | Command | Any | Logs every item drop this machine has. |
| `raf.Inventory.PickUpNearest` | Command | Local player | Picks up the nearest drop through the real interaction path. |
| `raf.Inventory.Close` | Command | Local player | Requests closing the open container. |
| `raf.Inventory.Give <item> [count] [player]` | Command | Host | Adds items to a player's inventories. |
| `raf.Online.Debug` | Variable | Any | Prints session events on screen. |
| `raf.Save.Debug` | Variable | Host | Shows the world save's state and labels saved actors. |
| `raf.Save.Now` | Command | Host | Saves the world now. |
| `raf.Save.Info` | Command | Host | Logs the world save's contents. |
| `raf.Save.DeletePIEWorld` | Command | Editor | Deletes the world PIE continues in a map. |
| `raf.Settings.Debug` | Variable | Local player | Prints settings applies, reverts and rebinds on screen. |
| `raf.UI.Debug` | Variable | Local player | Prints inventory screen and in-game menu state changes on screen. |
| `raf.Vehicles.Debug` | Variable | Any | Shows which vehicle each character rides, its base and its stay-based-in-air height. |
| `raf.VehicleParts.Debug` | Variable | Any | Draws every part's state and each hull's mass. |
| `raf.VehicleParts.Damage <PartId> <Amount>` | Command | Host | Damages or repairs parts. |
| `raf.VehicleParts.List` | Command | Any | Lists every vehicle's parts, controls and links. |
| `raf.Water.Debug` | Variable | Any | Draws the air volumes, and whether each character is in air or water. |
| `raf.Water.List` | Command | Any | Logs the air volumes, and whether each character is in air or water. |
| `raf.World.Debug` | Variable | Any | Draws this machine's terrain chunks. |
| `raf.World.DebugCaves` | Variable | Any | Draws points just inside the cave walls around the local player. |
| `raf.World.DebugCaveGraph` | Variable | Any | Draws the exact cave graph around the local player, where the caves look it up (1) or bent back into the world (2). |
| `raf.World.DebugOutposts` | Variable | Any | Draws the pockets the outpost plan carves for rooms around the local player. |
| `raf.World.DebugOutpostGrid` | Variable | Any | Draws each outpost's layout on its grid, with its sockets and inserts. |
| `raf.World.DebugBiomes` | Variable | Local player | Shows the depth, zone, biomes and surfaces at the view. |
| `raf.World.BiomeView <0-4>` | Variable | Any | Paints the terrain with surfaces, or debug colors per surface, biome, zone or cave. |
| `raf.World.Seed <seed>` | Variable | Host | Seed for the next new world. |
| `raf.World.ChunkHash [X Y [Z]]` | Command | Any | Builds a chunk and logs its mesh, shading and paint hashes. |
| `raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>] [chunk=<cm>]` | Command | Any | Builds every chunk around a point and logs mesh, shading and paint hashes of them all, with build times. |
| `raf.World.TestCaveCells` | Command | Any | Checks the exact Voronoi cell clipper the cave cells come from, that the caves' gathers agree, and an outpost's hall. |
| `raf.World.Layers` | Command | Any | Logs what each layer of the terrain has built and kept. |
| `raf.World.Verify` | Command | Any | Builds every piece the terrain's layers keep again and checks it matches. |
| `raf.World.Outposts [Radius]` | Command | Any | Logs the rooms the outpost plan puts near the local player. |
| `raf.World.GoToOutpost [player index]` | Command | Host | Moves a player into the nearest planned room, spawning it first. |
| `raf.World.TestOutpostState` | Command | Host | Checks that an outpost's state comes back the way the world generator saves it. |
| `raf.World.RebuildBiomes` | Command | Any | Compiles the biome library again and repaints the terrain. |

## General

Source: `Source/Raf/RafDebug.cpp`.

### `raf.Debug.ExecOn <PIE instance> <command>`

Runs `<command>` as the local player of PIE window `<instance>`, as if typed in that window's console. Instance 0 is the listen server's window, 1 the first client's. Editor only, and only with single-process PIE ("Run Under One Process", the default), where every window's world lives in the editor. It says so when the instance doesn't exist or has no local player.

```
raf.Debug.ExecOn 1 raf.Inventory.List
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster 100
```

### `raf.Debug.Noclip [player index] [speed]`

Host only, in PIE and development builds, and needs no cheats on. The first call takes the player out of their character into a spectator pawn with no collision, which flies through terrain, vehicles and everything else. The second call puts them back into their character where the spectator is: its eyes go where the camera was, at the nearest spot with room. If there's none, such as inside rock, the player stays in noclip and the reply says so; fly somewhere open and run it again. The player index is the join order: 0 is the host (the default), 1 the first client to join. The speed, in cm/s, applies to the first call; without it, the spectator flies at its own speed (1200 for the engine's spectator).

```
raf.Debug.Noclip 1 5000
raf.Debug.Noclip 1
```

- **Controls** are the engine spectator's: WASD or the arrow keys move, E or Space go up, Q, C or Ctrl go down, and the mouse looks. Raf's look sensitivity and invert Y don't apply. Gamepad sticks work too.
- **The character** waits hidden where the player left it, with no collision and no movement, and keeps its inventory. Collision doesn't replicate, so other clients still have it there: walking into that spot can stutter while the server lets them through. It doesn't ride a moving vehicle.
- **How it works.** It uses the engine's spectating state on `ARafPlayerController` (`BeginNoclip`, `EndNoclip`). The spectator exists only on the player's own machine, which reports its view to the server four times a second. The server keeps terrain collision around that view, so there's ground where the character comes back. `NoclipSpeed` replicates to the player, and their machine spawns the spectator once both it and the loss of the character have arrived.
- **Saving and leaving.** The world save stores a player in noclip from the character they left: where it waits, and its inventory. A player who leaves while in noclip is saved the same way, and their character is removed with them.

## Grabbing

Source: `Source/Raf/Grabbing/RafGrabberComponent.cpp`. See `Source/Raf/Grabbing/README.md`.

### `raf.Grabbing.Debug` (0/1)

Draws, on the machines that pull a held item (the server's window and the holder's), a line from the item's center to its hold point with a point there: green while the pull is under Hold Force, yellow at it.

## Interaction

Source: `Source/Raf/Interaction/RafInteractorComponent.cpp`. See `Source/Raf/Interaction/README.md`.

### `raf.Interaction.Debug` (0/1)

Draws the local player's interaction trace from the eyes along the camera direction: green while it focuses an interactable, red otherwise.

## Inventory

Source: `Source/Raf/Inventory/RafInventoryDebug.cpp`. See `Source/Raf/Inventory/README.md`, which has full test runs built from these commands.

Inventories are named by component, `Inventory` or `Hotbar`, or `container` for the open container; names ignore case. Slots count from 0. The request commands go through `URafInventoryUserComponent`, like the UI, so the server checks them and logs a `LogRaf` line for each one it rejects. They send nothing when the slot looks empty on this machine.

### `raf.Inventory.Debug` (0/1)

Lists the window's own player's inventories and open container on that window's screen (left side), and labels every item drop with its item and count.

### `raf.Inventory.List`

Logs the local player's inventories and open container to `LogRaf`, with "host" or "client" and the player's name in the header.

### `raf.Inventory.ListAll`

Logs every inventory this machine has to `LogRaf`, other players' included, each marked yours or not yours and who it replicates to. On a client, other players' inventories show no slots, because player inventories replicate to their owner only.

### `raf.Inventory.Move <from> <slot> <to> <slot> [count]`

Asks the server to move items. The count defaults to the whole stack and isn't checked locally, so bad counts reach the server's checks.

```
raf.Inventory.Move Inventory 0 Hotbar 0 4
raf.Inventory.Move container 3 Inventory 5
```

### `raf.Inventory.QuickMove <from> <slot>`

Asks the server to move a whole slot to the other side, as Shift+click does: between the player's own inventories and the open container, or between the player's own inventories when none is open.

### `raf.Inventory.Drop <from> <slot> [count]`

Asks the server to drop items into the world. The count defaults to the whole stack.

### `raf.Inventory.ListDrops`

Logs every item drop this machine has to `LogRaf`: name, item and count, location, and whether it's moving or at rest. Run it in each window to see what replicated where.

### `raf.Inventory.PickUpNearest`

Turns the local player toward the nearest drop within the interactor's reach, then presses Interact once the interaction trace focuses it, so the pickup goes through the real path: focus, prompt, server RPC, reach and room checks. It logs the prompt and whether it was greyed out, or what the trace focused if it gave up (after 2 s).

### `raf.Inventory.Close`

Asks the server to close the local player's open container.

### `raf.Inventory.Give <item asset name> [count] [player index]`

Host only. Adds items to a player's own inventories the way pickups do: topping up matching stacks, then `Inventory`, then the hotbar. The item is an asset name from `Content/Inventory/Items`, such as `DA_Rope`. The count defaults to 1. The player index is the join order: 0 is the host (the default), 1 the first client to join. The log line says how many fit.

```
raf.Inventory.Give DA_Rope 15 1
```

## Online

Source: `Source/Raf/Online/RafSessionSubsystem.cpp`. See `Source/Raf/Online/README.md`.

### `raf.Online.Debug` (0/1)

Prints session events (hosting, joining, leaving, network failures) on screen too. They always go to `LogRaf` with an `Online:` prefix.

## Save

Source: `Source/Raf/Save/RafSaveDebug.cpp`. See `Source/Raf/Save/README.md`. Only the host has the world save, so these run in the listen server's window, apart from the editor's `raf.Save.DeletePIEWorld` (instance 0 with `raf.Debug.ExecOn`); on a client they say so.

### `raf.Save.Debug` (0/1)

On the host's screen (right side), shows the save's status, its file, the last save, the saved state's counts and the player records, and labels every saved actor with its save ID.

### `raf.Save.Now`

Saves the world at once. `LogRaf` says when the file is written.

### `raf.Save.Info`

Logs the world save to `LogRaf`: status, file, last save, every saved actor (ID, class for spawned ones, position, speed, saved objects), destroyed placed actors and player records.

### `raf.Save.DeletePIEWorld [Map]`

In the editor's console, with PIE stopped: deletes the world PIE continues in the open map (`PIE_<map>`), or in the named one (`raf.Save.DeletePIEWorld Lvl_WorldGenTest`), so the next PIE there starts a new world. `LogRaf` says what it deleted.

## Settings

Source: `Source/Raf/Settings/RafSettingsWidget.cpp`. See `Source/Raf/Settings/README.md`.

### `raf.Settings.Debug` (0/1)

Prints what the settings screen applies, reverts and rebinds on screen too. It always goes to `LogRaf` with a `Settings:` prefix.

## UI

Source: `Source/Raf/UI/RafInventoryScreenComponent.cpp` and `RafGameMenuComponent.cpp`. See `Source/Raf/UI/README.md`.

### `raf.UI.Debug` (0/1)

Prints each state change of the local player's inventory screen (open or closed, and the container) and in-game menu (open or closed, and the page) on screen.

## Vehicles

Source: `Source/Raf/RafCharacterMovementComponent.cpp`. See "Riding" in `Source/Raf/Vehicles/README.md`.

### `raf.Vehicles.Debug` (0/1)

Shows above each character, from this machine's state: its net role (authority, autonomous or simulated), the vehicle it rides, its movement base, how far below it a floor of the vehicle keeps it based in the air, and the seat it's in. For riders it also draws an arrow from the feet for the velocity a jump-off would take (half a second of travel) and a point at the hull's center of mass. Compare the windows to see what the host, the owning client and the other clients each work out.

## Vehicle parts

Source: `Source/Raf/VehicleParts/RafVehiclePartsComponent.cpp` and `RafVehiclePartsDebug.cpp`. See `Source/Raf/VehicleParts/README.md`.

Parts are named by ID: `PartId`, else `<mount>.<component>` such as `LeftEngine.Thruster`, or the component's name for a part directly on the vehicle. `raf.VehicleParts.List` shows them.

### `raf.VehicleParts.Debug` (0/1)

Draws, from this machine's state: each part's ID, on/off state, health and thrust, an arrow showing which way each thruster pushes, and each vehicle's hull mass.

### `raf.VehicleParts.Damage <PartId> <Amount>`

Host only. Damages the parts with that ID on every vehicle; a negative amount repairs. Replies with each part's health and whether it broke.

```
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster 100
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster -100
```

### `raf.VehicleParts.List`

Lists every vehicle's parts (ID, class, owner, on/off, health, thrust), its controls with their output values, and its links with their scale, as this machine sees them. Only the server has a control's values. Replies in the console only.

## Water

Source: `Source/Raf/Water/RafWaterSubsystem.cpp`. See `Source/Raf/Water/README.md`.

### `raf.Water.Debug` (0/1)

Draws, from this machine's state, every air volume's shapes, labeled `<owner>.<component>`, and above each character `air` or `water` (with the volume it's in), its movement mode and its net role. The label sits above `raf.Vehicles.Debug`'s, so both can be on.

### `raf.Water.List`

Logs the same to `LogRaf`, from this machine's state: whether the world outside air volumes is water, every air volume with its shapes' bounds, and each character's place and state. Run it in each window to compare them in one log.

## World

Source: `Source/Raf/World/RafWorldGenerator.cpp` and `RafWorldDebug.cpp`, and `RafBiomeSubsystem.cpp` and `RafBiomesDebug.cpp` for the biome ones, which need a world generator with a Biome Library. See `Source/Raf/World/README.md`, `Generation.md`, `OutpostPlan.md` and `Biomes.md`, and `Source/Raf/Outposts/README.md`.

### `raf.World.Debug` (0/1)

Draws the terrain chunks this machine has: green shown, cyan far, blue collision only, yellow building. Lists the seed, the chunk counts and the build times on screen. Far chunks show past Detail Radius around this window's player. Blue chunks show around vehicles on every machine, and around clients on the host. Only chunks with terrain are drawn: the empty ones, all water or all rock, are only counted.

### `raf.World.DebugCaves` (0/1)

Draws orange points on a 6 m grid within 150 m of this window's view, in every direction, wherever a point lies less than 6 m inside a cave wall. The tunnels and hollow cells show through the rock as outlines, and a hollow cell doesn't fill the view with points. Finding them is slow, so they're found again only when the view has moved 40 m. Both machines draw the same caves, since they come from the seed.

### `raf.World.DebugCaveGraph` (0/1/2)

Draws the exact cave graph (the cave graph layer, see `Source/Raf/World/Generation.md`) within 600 m of this window's view, through the rock. Edges are orange through rock, yellow along hall walls, cyan inside halls, red where cut at Max Reach and dark grey where erased (Cave Edge Erase Chance), which carve nothing; junctions are magenta, and sites white, blue when hollow and grey when they gave way to a neighbour. With `1` it draws the graph where the caves look it up, before the noise bends it into the tunnels, so it lies up to Cave Meander of a cell (about 90 m with `BP_WorldGenerator`) off the tunnels. With `2` it bends each edge back into the world in pieces of up to 20 m, so the edges run along the middle of the tunnels `raf.World.DebugCaves` outlines; the bend back takes a few rounds of search, so it's close rather than exact. The graph goes on above the ground, where it carves nothing. Building cells is slow the first time, so the graph is found again only when the view has moved 40 m, and turning it on deep underground can hitch for a moment. Both machines draw the same graph, since it comes from the seed.

### `raf.World.DebugOutposts` (0/1)

Draws the pockets the outpost plan carves for rooms (see `Source/Raf/World/OutpostPlan.md`) within 4 km of this window's view, through the rock: green where this machine has the room, magenta where it doesn't yet, and grey where a room gave way to a closer neighbour's and carves nothing. A line on screen gives how many rooms there are, how many this machine has, and how far away the nearest is, in which region. The rooms are found again each time the view moves 100 m. Both machines draw the same boxes, since the plan comes from the seed; the server spawns rooms within Outpost Spawn Radius of players, and clients get them through replication.

### `raf.World.DebugOutpostGrid` (0/1)

Draws each outpost's layout on its grid (`Source/Raf/Outposts/README.md`), through walls: each cell as a blue box, and each socket as a circle on its face, green where it connects to a neighbour's and red where it's open, with a line toward a shaft's side and a yellow circle inside where an insert stands on the face. Every machine has the layouts, so a line on screen counts how many of their modules and inserts this machine has, and how many sockets connect.

### `raf.World.DebugBiomes` (0/1)

Shows, for the window's own player: the depth below sea level at the view, the depth zone, the Temperature and Richness map values, how far inside a cave the view is, and the biomes there. Where the view meets the terrain (within 200 m, through any vehicle around it), it adds the slope, the ground shape, the biomes and the surfaces, and marks the spot in yellow. With a debug view on, it lists the view's colors, each name in its color.

### `raf.World.BiomeView <0-4>`

Repaints the terrain this machine has: 0 (the default) with the surfaces, 1 a debug color per surface, 2 per biome, 3 per depth zone, 4 caves (blue seafloor, orange caves). Magenta is ground that no biome covers. Single-process PIE windows share console variables, so every window switches.

```
raf.World.BiomeView 3
raf.World.BiomeView 0
```

### `raf.World.Seed <seed>`

The seed the server uses for the next new world, instead of the world generator's Fixed Seed or a random one. 0 (the default) means no override. A saved world keeps its own seed, and PIE continues the map's saved world by default, so to try a seed, untick Editor Preferences > General > Raf Save > Save In PIE or run `raf.Save.DeletePIEWorld`. Set it before starting PIE.

### `raf.World.ChunkHash [X Y [Z]] [far]`

Builds the terrain chunk at world position X, Y, Z from scratch and logs its coordinates, seed, vertex and triangle counts, mesh hash (vertex positions and triangles), shading hash (normals and UV0) and build time. Without a position it uses the local pawn's; without Z, it takes the chunk the ground passes through at X, Y, since most chunks are empty. With `far` last, it builds the far chunk there instead, with its skirts and finer paint. With a Biome Library it also paints the chunk with its surfaces, whatever `raf.World.BiomeView` shows, and logs the paint hash. Run it with the same position on the host and a client: equal hashes mean both machines build, shade and paint the same terrain there. Give a Z below the ground to check a cave chunk. Compare only builds of one kind: on Windows (MSVC) the editor compiles with precise floating point and Game targets, such as packaged games, with fast, so their hashes can differ; on the Mac both are precise.

```
raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000
raf.Debug.ExecOn 1 raf.World.ChunkHash 1000 2000
raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000 -20000
raf.Debug.ExecOn 1 raf.World.ChunkHash 1000 2000 -20000
raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000 -20000 far
raf.Debug.ExecOn 1 raf.World.ChunkHash 1000 2000 -20000 far
```

### `raf.World.HashArea [Radius [X Y [Z]]] [seed=<Seed>] [chunk=<cm>]`

Builds every near and every far terrain chunk within Radius (in cm, 20000 by default) of a point from scratch, on worker threads, and logs three hashes of them all: the meshes (vertex positions to a tenth of a millimeter, and triangles), the shading (the vertex normals, which steer the paint, and the normals the triangles are lit with, both to a ten-thousandth, and UV0 to a tenth of a millimeter) and the paint (8-bit weights and surface columns). Without a position it uses the local pawn's, or the view's without a pawn; without Z, the ground's at X, Y. Without `seed=` it uses the world's seed; with another seed it builds that seed's terrain and biomes from the generator's settings. With `chunk=`, near chunks are that many cm wide (800 to 12800, the range of the generator's Chunk Size, rounded down to whole cells) instead of the generator's Chunk Size, as in a level whose generator sets that, so hashes recorded at another chunk size can be compared; the chunks this machine plays with are then a different size and aren't compared. The game waits while it builds: with `Lvl_WorldGenTest`'s 64 m chunks, a 500 m radius takes in about 3,000 chunks and about a second on the Mac's 16 cores, and with `chunk=12800` about 470; half the Chunk Size means about eight times the chunks. It refuses more than 4,096 chunks, a negative radius, a radius or position beyond 10¹² cm, a `chunk=` outside 800–12800 cm, and an argument it doesn't understand. Results and refusals go to `LogRaf`, once on every console.

The log line also gives the chunk counts, the terrain recipe's hash (see `raf.World.Layers`; a changed setting changes it, so it tells a changed setting from a changed result), the chunk and cell sizes, whether Flat Shading is on (it changes the shading hash but not the recipe), the biome library and its biome hash, the platform and build, and the build times on worker threads. With the world's seed, it compares the meshes of the chunks this machine already has with their fresh builds; a mismatch logs a warning, and means a chunk's result depends on how or when it was built, unless the code changed after the chunk was built, as with a Live Coding patch. Their shading and paint aren't compared: those hashes aren't kept for streamed chunks, and their paint shows whatever `raf.World.BiomeView` asks for. The fresh builds are painted with the surfaces whatever the view. It always builds on a terrain field of its own, even for the world's seed, so it shares no layer caches with streaming and the comparison above compares two separate builds; if the generator's settings changed since play started, it says so and skips the comparison. Then it does what `raf.World.Verify` does, for that field: its layers kept what the builds worked out, from several threads at once, and every piece they kept must match a fresh build. Every chunk's hashes and counts go to `Saved/WorldHashes/HashArea_<time>_<machine>_seed<seed>.txt`, after one summary line, with lines ending in `\n` on every platform, so two runs of one build compare with a plain diff to find the chunks that differ.

Use it before and after a change to the terrain code: equal hashes mean the change left the terrain's shape, shading and paint as they were. `Source/Raf/World/Generation.md` has the baselines and a way to run it without opening the editor. Run it with the same position on the host and a client to check that both build the same terrain. As with `raf.World.ChunkHash`, compare only builds of one kind.

```
raf.World.HashArea
raf.World.HashArea 50000 0 0 seed=526522012
raf.World.HashArea 30000 -237000 -411000 -60000
raf.Debug.ExecOn 1 raf.World.HashArea 30000 0 0
```

### `raf.World.TestCaveCells`

Checks the exact Voronoi cell clipper the cave cells come from (`FRafVoronoiCell`) on four layouts of sites: a cubic lattice and a flat one, where every vertex is a tie between eight sites, coarse jitter, where ties come by chance, and jittered sites like the caves'. For the 27 middle sites of each it checks that each cell comes out the same, to the bit, whether its sites come nearest first, farthest first or by ID; that it's closed; that no site lies inside a vertex's sphere; that the lattices' cells have their exact volume; and that cells sharing a vertex agree on it. It logs a line per layout, with how many exact ties the IDs broke and how many cells failed each check. Then, on the world generator's settings and seed 526522012, it looks up the cave distance at 1,200 points around three of the hash baselines' places, each through the point's own gather of the cave graph, its 16 m block's share of a 256 m gather (as chunk builds take theirs) and the 256 m gather itself, and logs how many came out differently: any that do mean a gather or its filter misses an edge or a site. Then, around the planned room nearest a point a kilometre under (0, 0), it checks that the room's cell is solid through the cave sites' raw stages and hollow through all of them, their tile and the cave cells, and 600 points in and around the room's pocket: that those inside and up to 4 m outside are open water, and that each comes out the same through the three gathers. Its line gives the room's region and floor, and how high the room hangs above its hall's floor; the fifth hash baseline in `Source/Raf/World/Generation.md` is centered on that room's pocket, 4.5 m above the floor. A last line says whether every case passed.

### `raf.World.Layers`

Logs each layer of this machine's terrain (see `Source/Raf/World/Generation.md`): how many pieces it keeps and the memory they take, how many it has built and how long those builds took in all, on whichever threads built them, less the time they spent building or waiting for earlier layers' pieces (which those layers count, so the times add up), how many reads its cache served without a build, how many waited for another thread that was building the same piece and for how long, how often the cache was emptied for growing past its limit, and what's particular to its pieces: for the outpost plan, the regions' size, how many hold a room or placed one that gave way, and how far from its cell's faces and how deep under the ground a room must be; for the cave cells, their faces, vertices, sites read, farthest vertex and truncated cells; and for the cave graph, its edges by kind. A piece being built is built once, so a layer has built more pieces than it keeps only when its cache has been emptied (`raf.World.Verify`'s fresh builds don't count). The line starts with the seed and the terrain recipe's hash, which leaves out the seed and must be the same on every machine; each machine also logs it, as `terrain recipe <hash>`, when it starts generating.

```
raf.Debug.ExecOn 0 raf.World.Layers
raf.Debug.ExecOn 1 raf.World.Layers
```

### `raf.World.Verify`

Builds every piece the layers of this machine's terrain keep again from scratch, without touching their caches, and compares each with the kept one. All matching means the pieces depend only on their inputs; a mismatch logs a warning naming the pieces, and means a piece depends on more, such as the thread or the order it was built in. Layers are checked earliest first, since a layer reads the ones before it. Then it checks what kept pieces must agree on among themselves: that the kept cave cells agree on every vertex they share (the same four sites, at the same position to the bit, each pair of cells that doesn't named once) and that none had a clipper error (a flat or inside-out vertex made while clipping, or a site that cut every vertex). A problem there logs a warning too, and means a bug in how the pieces are built, such as in the cell clipper or its search, not that they depend on the thread or the order. Pieces dropped when a cache was emptied can't be checked, and the line says when that happened. Run it after playing a while, when the caches are full: chunk builds fill the outpost plan and the cave sites, cells and graph, and `raf.World.HashArea` checks its own.

### `raf.World.Outposts [Radius]`

Logs the rooms the outpost plan puts within Radius cm (500000, 5 km, by default) of the local player's pawn, or its view without one, nearest first, at most 20: each room's region, where its floor is, how far under the ground and how far away, how high it hangs above its hall's floor (the first rock straight down, looked for up to 600 m down), and whether this machine has the room. Both machines list the same rooms, since the plan comes from the seed. Refuses a radius that takes in more than 4,096 regions.

```
raf.Debug.ExecOn 0 raf.World.Outposts
raf.Debug.ExecOn 1 raf.World.Outposts 1000000
```

### `raf.World.GoToOutpost [player index]`

Host only. Moves the player at that index in join order (0, the default, is the host) onto the floor of the nearest planned room, spawning the room first, facing the outpost's -X side. It searches up to 12 km away; farther would read too many regions. Rooms float in the middle of their halls; players can swim there, and this is the quick way. It refuses a player in noclip, who has no character on the server: run `raf.Debug.Noclip` with their index first. It moves the server's copy of the character, and a client's follows through movement correction.

```
raf.Debug.ExecOn 0 raf.World.GoToOutpost
raf.Debug.ExecOn 0 raf.World.GoToOutpost 1
```

### `raf.World.TestOutpostState`

Host only, in a game that has begun play, such as PIE. Checks that an outpost's state comes back the way the world generator saves it (see `Source/Raf/World/OutpostPlan.md`):
- It spawns two of Outpost Class far above the seafloor, or without one, two of the first outpost in the level (`BP_TestOutpost` in `Lvl_WorldGenTest`); without either, it refuses. It attaches one to the other, as a container would be. It also attaches a plain pawn to the outer one on a mount of its own, as a creature might be, and gives the attached one and the pawn a Raf Save of their own.
- It turns every toggle in both on, their modules' and inserts' included, and the pawn's Can Be Damaged off, writes their state as the generator does, and puts it through a SaveGame archive. It checks that the world save leaves the attached ones to the outer one once that is registered as saved by another.
- It destroys them, spawns and attaches them again, and reads the state back. Every toggle must be on again, with its load hook having moved what it's attached to (a door's leaf). The pawn's field must be back, and both Raf Saves must have broadcast On Loaded once.

Its line lists the objects saved by key: for the outpost, `Module_-1_0_0.DoorToggle` (the airlock's door) and `Insert_0_2_0_PosY.DoorToggle` (the small door), the same under `Root.` for the attached one's, and `TestPawnMount` for the pawn. It removes them after. They're outside the outpost plan, so the generator neither saves nor counts them.

```
raf.Debug.ExecOn 0 raf.World.TestOutpostState
```

### `raf.World.RebuildBiomes`

Compiles the world generator's Biome Library again, into a new recipe and terrain field with the same terrain, and repaints this machine's terrain, without touching its collision, so edits to surface, biome and library assets made during PIE show at once. It logs the new biome hash, and `LogRaf` gets any warnings about the library. Each window has its own terrain:

```
raf.Debug.ExecOn 0 raf.World.RebuildBiomes
raf.Debug.ExecOn 1 raf.World.RebuildBiomes
```

## Engine commands used in testing

| Command | What it's for |
| --- | --- |
| `p.Chaos.DebugDraw.Enabled 1` with `p.Net.DebugDraw.ShowRepMode 1` | Marks where clients receive a vehicle's physics states: yellow for Predictive Interpolation, green for the old Default mode. See `Source/Raf/Vehicles/README.md`. |
| `np2.PredictiveInterpolation.DrawDebugTargets 1` | Draws the received physics targets large and the extrapolated ones small. |
| `p.Resim.RewindBeforeAdvance` | Prints 0 when `Config/DefaultEngine.ini`'s setting is in effect; at 1, clients never apply a vehicle's replicated physics state. See `Source/Raf/Vehicles/README.md`. |
| `p.NetShowCorrections 1` | Draws a capsule wherever the server corrected a character, and logs it to `LogNetPlayerMovement`. Use it with network emulation (`NetEmulation.PktLag 50`), since PIE has no lag otherwise. |

## Command-line options

Not console commands, but passed to the game the same way in tests:

| Option | What it's for |
| --- | --- |
| `-RafPlayerKey=<key>` | Development builds: the player key the world save files this player's record under, in place of the platform ID. See `Source/Raf/Save/README.md`. |
| `+connect_lobby <lobby ID>` | Joins a Steam lobby at startup, as Steam does for an invite when the game isn't running. See `Source/Raf/Online/README.md`. |
