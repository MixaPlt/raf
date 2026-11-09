# Console commands

Every console variable and command Raf defines, plus the engine ones its READMEs use for testing. Each system's README explains when to use them in its test steps; this page lists them all in one place.

## Using them

- **Open the console** with the backtick key (`` ` ``) in a PIE window or a development build. Shipping builds have no console, and the commands and the Inventory and Save variables are compiled out of them.
- **Variables** (`raf.<System>.Debug`, `raf.Biomes.View` and `raf.World.Seed`) take a value: `raf.Interaction.Debug 1` turns one on, `0` turns it off, and the name alone prints the current value. All of them start off (0).
- **Each PIE window's console acts for that window's player** and that window's world. So a command that reads "this machine" shows what that window's machine has, and one that says "host only" must run in the listen server's window.
- **Drive every window from one console** with `raf.Debug.ExecOn <PIE instance> <command>`: instance 0 is the listen server's window, 1 the first client's, and so on.
- **Where results go.** Commands reply in the console. The `List`, `Info`, `ChunkHash` and `Rebuild` commands also write to `LogRaf`, with `[host]` or `[client]` in front, so the results of every window end up in one log (`Saved/Logs/Raf.log`, or `GetLogEntries` through Unreal MCP).

## Quick reference

| Name | Kind | Runs on | What it does |
| --- | --- | --- | --- |
| `raf.Biomes.Debug` | Variable | Local player | Shows the depth, zone, biomes and surfaces at the view. |
| `raf.Biomes.View <0-4>` | Variable | Any | Paints the terrain with surfaces, or debug colors per surface, biome, zone or cave. |
| `raf.Biomes.Rebuild` | Command | Any | Compiles the biome library again and repaints the terrain. |
| `raf.Debug.ExecOn <instance> <command>` | Command | Editor | Runs a command as another PIE window's player. |
| `raf.Debug.Ghost [player] [speed]` | Command | Host | Noclip for any player, at a fly speed if given. |
| `raf.Debug.Fly [player] [speed]` | Command | Host | Flying, with collision, for any player, at a fly speed if given. |
| `raf.Debug.Walk [player]` | Command | Host | Ends ghost or fly and restores the fly speed. |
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
| `raf.Settings.Debug` | Variable | Local player | Prints settings applies, reverts and rebinds on screen. |
| `raf.UI.Debug` | Variable | Local player | Prints inventory screen and in-game menu state changes on screen. |
| `raf.VehicleParts.Debug` | Variable | Any | Draws every part's state and each hull's mass. |
| `raf.VehicleParts.Damage <PartId> <Amount>` | Command | Host | Damages or repairs parts. |
| `raf.VehicleParts.List` | Command | Any | Lists every vehicle's parts, controls and links. |
| `raf.World.Debug` | Variable | Any | Draws this machine's terrain chunks. |
| `raf.World.Seed <seed>` | Variable | Host | Seed for the next new world. |
| `raf.World.ChunkHash [X Y]` | Command | Any | Builds a chunk and logs its hash and paint hash. |

## General

Source: `Source/Raf/RafDebug.cpp`.

### `raf.Debug.ExecOn <PIE instance> <command>`

Runs `<command>` as the local player of PIE window `<instance>`, as if typed in that window's console. Instance 0 is the listen server's window, 1 the first client's. Editor only, and only with single-process PIE ("Run Under One Process", the default), where every window's world lives in the editor. It says so when the instance doesn't exist or has no local player.

```
raf.Debug.ExecOn 1 raf.Inventory.List
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster 100
```

### `raf.Debug.Ghost [player index] [fly speed]`, `raf.Debug.Fly [player index] [fly speed]`, `raf.Debug.Walk [player index]`

Host only, in PIE and development builds. They do what the engine's `ghost`, `fly` and `walk` cheats do, but to any player, and without cheats being on: Ghost turns the character's collision off and makes it fly (noclip), Fly makes it fly with collision, and Walk ends either one (collision on, falling). The player index is the join order: 0 is the host (the default), 1 the first client to join. They run on the server's copy of the character and, through `ACharacter`'s client RPCs, on the owning client's, so the server doesn't pull the player back.

The fly speed, in cm/s, sets that player's Max Fly Speed (600 by default) on the server and, through `ARafPlayerController::ClientDebugSetMaxFlySpeed`, on the player's own machine, since the two must match. Without one, the speed stays as it is. Walk puts back the speed the character's Blueprint sets.

```
raf.Debug.Ghost 1 3000
raf.Debug.Walk 1
```

A ghost has no collision, so it stops overlapping a vehicle's boarding volume and probably counts as having left the vehicle; Walk inside the volume should board it again.

The engine's own cheats do the same for the player who types them. Outside the editor, cheats are off in multiplayer, so turn them on first: the host types `EnableCheats` then `ghost`, and a client types `ServerExec EnableCheats` then `ServerExec ghost` (without `ServerExec`, only the client's copy changes and the server pulls it back).

## Biomes

Source: `Source/Raf/Biomes/RafBiomeSubsystem.cpp` and `RafBiomesDebug.cpp`. See `Source/Raf/Biomes/README.md`. All three need a world generator with a Biome Library.

### `raf.Biomes.Debug` (0/1)

Shows, for the window's own player: the depth below sea level at the view, the depth zone, the Temperature and Richness map values, how far inside a cave the view is, and the biomes there. Where the view meets the terrain (within 200 m, through any vehicle around it), it adds the slope, the ground shape, the biomes and the surfaces, and marks the spot in yellow. With a debug view on, it lists the view's colors, each name in its color.

### `raf.Biomes.View <0-4>`

Repaints the terrain this machine has: 0 (the default) with the surfaces, 1 a debug color per surface, 2 per biome, 3 per depth zone, 4 caves (blue seafloor, orange caves). Magenta is ground that no biome covers. Single-process PIE windows share console variables, so every window switches.

```
raf.Biomes.View 3
raf.Biomes.View 0
```

### `raf.Biomes.Rebuild`

Compiles the world generator's Biome Library again and repaints this machine's terrain, without touching its collision, so edits to surface, biome and library assets made during PIE show at once. `LogRaf` gets any warnings about the library. Each window has its own terrain:

```
raf.Debug.ExecOn 0 raf.Biomes.Rebuild
raf.Debug.ExecOn 1 raf.Biomes.Rebuild
```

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

Source: `Source/Raf/Save/RafSaveDebug.cpp`. See `Source/Raf/Save/README.md`. Only the host has the world save, so these run in the listen server's window (instance 0 with `raf.Debug.ExecOn`); on a client they say so.

### `raf.Save.Debug` (0/1)

On the host's screen (right side), shows the save's status, its file, the last save, the saved state's counts and the player records, and labels every saved actor with its save ID.

### `raf.Save.Now`

Saves the world at once. `LogRaf` says when the file is written.

### `raf.Save.Info`

Logs the world save to `LogRaf`: status, file, last save, every saved actor (ID, class for spawned ones, position, speed, saved objects), destroyed placed actors and player records.

## Settings

Source: `Source/Raf/Settings/RafSettingsWidget.cpp`. See `Source/Raf/Settings/README.md`.

### `raf.Settings.Debug` (0/1)

Prints what the settings screen applies, reverts and rebinds on screen too. It always goes to `LogRaf` with a `Settings:` prefix.

## UI

Source: `Source/Raf/UI/RafInventoryScreenComponent.cpp` and `RafGameMenuComponent.cpp`. See `Source/Raf/UI/README.md`.

### `raf.UI.Debug` (0/1)

Prints each state change of the local player's inventory screen (open or closed, and the container) and in-game menu (open or closed, and the page) on screen.

## Vehicle parts

Source: `Source/Raf/VehicleParts/RafVehiclePartsComponent.cpp` and `RafVehiclePartsDebug.cpp`. See `Source/Raf/VehicleParts/README.md`.

Parts are named by ID: `PartId`, or `<mount>.<component>` such as `LeftEngine.Thruster`. `raf.VehicleParts.List` shows them.

### `raf.VehicleParts.Debug` (0/1)

Draws, from this machine's state: each part's ID, on/off state, health and thrust, an arrow showing which way each thruster pushes, and each vehicle's hull mass.

### `raf.VehicleParts.Damage <PartId> <Amount>`

Host only. Damages the parts with that ID on every vehicle; a negative amount repairs. Replies with each part's health and whether it broke.

```
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster 100
raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster -100
```

### `raf.VehicleParts.List`

Lists every vehicle's parts (ID, class, owner, on/off, health, thrust), its controls with their output values, and its links, as this machine sees them. Replies in the console only.

## World

Source: `Source/Raf/World/RafWorldGenerator.cpp` and `RafWorldDebug.cpp`. See `Source/Raf/World/README.md`.

### `raf.World.Debug` (0/1)

Draws the terrain chunks this machine has: green shown, blue collision only, yellow building. Lists the seed and chunk counts on screen. Blue chunks show around vehicles on every machine, and around clients on the host.

### `raf.World.Seed <seed>`

The seed the server uses for the next new world, instead of the world generator's Fixed Seed or a random one. 0 (the default) means no override. A saved world keeps its own seed, and PIE continues the map's saved world by default, so to try a seed, untick Editor Preferences > General > Raf Save > Save In PIE or delete `Saved/SaveGames/Worlds/PIE_<map>`. Set it before starting PIE.

### `raf.World.ChunkHash [X Y]`

Builds the terrain chunk at world position X, Y from scratch (default: under the local pawn) and logs its seed, vertex and triangle counts, hash and build time. With a Biome Library it also paints the chunk with its surfaces, whatever `raf.Biomes.View` shows, and logs the paint hash. Run it with the same X Y on the host and a client: equal hashes mean both machines build and paint the same terrain there.

```
raf.Debug.ExecOn 0 raf.World.ChunkHash 1000 2000
raf.Debug.ExecOn 1 raf.World.ChunkHash 1000 2000
```

## Engine commands used in testing

| Command | What it's for |
| --- | --- |
| `p.Chaos.DebugDraw.Enabled 1` with `p.Net.DebugDraw.ShowRepMode 1` | Marks where clients receive a vehicle's physics states: yellow for Predictive Interpolation, green for the old Default mode. See `Source/Raf/Vehicles/README.md`. |
| `np2.PredictiveInterpolation.DrawDebugTargets 1` | Draws the received physics targets large and the extrapolated ones small. |
| `ModelContextProtocol.StartServer` | Starts the Unreal MCP server in the editor, when Auto Start Server is off. |

## Command-line options

Not console commands, but passed to the game the same way in tests:

| Option | What it's for |
| --- | --- |
| `-RafPlayerKey=<key>` | Development builds: the player key the world save files this player's record under, in place of the platform ID. See `Source/Raf/Save/README.md`. |
| `+connect_lobby <lobby ID>` | Joins a Steam lobby at startup, as Steam does for an invite when the game isn't running. See `Source/Raf/Online/README.md`. |
