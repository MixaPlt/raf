# Megastructures

Landmarks built from modules on a grid, with doors, panels and adapters in their openings. Where they stand in the world is the World system's megastructure plan (`Source/Raf/World/MegastructurePlan.md`), whose generator spawns and saves them. This folder includes nothing from World.

Each kit of modules has a doc of its own. Read the one the task needs:
- `Greybox.md`: the greybox set, its inserts and the test outpost.
- `ResearchOutpost.md`: the airlock exit and the intersection.

These are the user's design decisions:
- megastructures are built from modules, and each module holds its own air (2026-12-05)
- some modules will work with vehicles: they dock on certain modules only, left out of this first stage (2026-12-05 and 06)
- generated structures are megastructures, not "buildings": players will build by hand later, and that name is theirs (2026-12-05)
- megastructures are about 60 m across, 15 cells (2026-12-05)
- placement in the world comes later; until then megastructures are treated apart from world generation (2026-12-08)
- layouts are set by hand, and many will be laid out by hand before generation fills them (2026-12-12)
- the grid is 4 m cubes and quarter turns, with every module on cells and no free placements (2026-12-05 and 06). Each cell reaches from 1 m under its floor to 3 m over it, so a wall hatch's center is its face's center (2026-12-06).
- socket types are data assets, and an opening no insert closes stays open (2026-12-06)
- wall hatches are round, 2 m across and walked through; floor hatches are round, 1 m across, with a ladder; two shaft sockets' sides must match (2026-12-06). The square opening is 2.4 × 2.4 m (2026-12-07).
- doors, panels and adapters are inserts that stand in a face's opening, not kinds of socket. An adapter lets a module with a fixed opening join another type (2026-12-07).
- a modular megastructure's Blueprint can also be placed in a level by hand (2026-12-06)

## Files

| File | What it is |
|---|---|
| `RafMegastructure` | `ARafMegastructure`, the abstract base of every megastructure: replicated and always relevant, with the plan's region it stands in. |
| `RafGreyboxRoom` | `ARafGreyboxRoom`, the first megastructure and the generator's default: a test room with a sliding door and an air volume, built from engine cubes. |
| `RafModularMegastructure` | `ARafModularMegastructure`, the abstract base of megastructures built from modules: its **Layout** lists the modules by grid cell and turn, and its **Inserts** what stands in their openings. `FRafPlacedLayout` places a layout on the grid once: the module in each cell, the sockets and insert on each face, the parts to spawn and what's wrong with the layout, for spawning, the preview, the check and the debug view. |
| `RafMegastructureModule` | `ARafMegastructureModule`, the abstract base of module Blueprints: a replicated actor that holds a module's meshes, collision and air volume, with its **Footprint** and **Sockets** on the grid. |
| `RafMegastructureInsert` | `ARafMegastructureInsert`, the abstract base of insert Blueprints: a replicated actor that stands in one face's opening, with the **Type** it fits and, for an adapter, the **Other Type**. |
| `RafMegastructurePart` | `ARafMegastructurePart`, the abstract base of modules and inserts: replicated wherever its megastructure is, and dormant until its state changes. |
| `RafMegastructureGrid` | `ERafGridFace`, `FRafMegastructureSocket`, the socket type asset `URafMegastructureSocketType`, and `RafMegastructureGrid`'s turns, placements, faces, where an insert stands on a face, and `Connect`, the rule for which sockets join. |
| `RafMegastructureGridView` | `URafMegastructureGridViewComponent`, the editor-only `GridView` of modules and modular megastructures, which draws their grid in editor viewports, and `FRafGridView`, the shapes it and the grid's debug view draw. |

The grid's debug view and the state test are World's console commands for now (`Source/Raf/World/RafWorldDebug.cpp`).

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Spawns a modular megastructure's modules when it begins play, then its inserts, each attached to a replicated mount of its own, and destroys them with it. |
| Every machine | Has the layout, the Blueprint's or the level's, so it can place it on the grid (`PlaceLayout`) without the spawned modules. |
| Clients | Get the megastructure, its modules and inserts, and their state through replication. A megastructure is always relevant and its parts are relevant wherever it is, so late joiners get them too. Each reaches a client once and then sleeps until its state changes (see Dormancy). |

### The grid

- **Cells** are 4 m cubes (400 uu), the terrain's size though not aligned to its cells, numbered with integer `FIntVector`s in the megastructure's own space. Cell (0,0,0) is centered on its origin in X and Y, with its floor, where players walk, at Z = 0. A cell's floor center is `Cell * 400`, and the cell reaches from 100 cm under its floor to 300 cm over it, which puts a wall hatch's center on its face's center.
- **Faces:** six per cell (`ERafGridFace`): `PosX`, `NegX`, `PosY`, `NegY`, `Up` and `Down`.
- **Turns** are quarter turns of yaw, 0 to 3. Nothing tilts, so cells stay boxes aligned with the megastructure. A turn maps `PosX → PosY → NegX → NegY` and leaves `Up` and `Down` alone; a cell offset turns as `(X, Y) → (−Y, X)`.
- **Integers only:** footprints, sockets and placements are cells, faces and turns, so adjacency checks are exact. A transform is made only when a module spawns: `Location = Cell * 400`, `Yaw = Turns * 90`.

### Modules

A module class, a Blueprint based on `ARafMegastructureModule`, says how it sits on the grid in its class defaults, so anything can read that without spawning it:
- **Footprint:** the cells it fills, relative to its origin cell (0,0,0), which must be one of them. A module can span several cells.
- **Pivot:** the Blueprint's root is the origin cell's floor center. Moving a pivot later means fixing every placement.
- **Hull inside the footprint:** walls, floor and ceiling stay inside the module's cells, so neighbours never overlap and each keeps its own air and pressure hull. At a socket the hull comes out to the face in a flat ring 20 cm wide around the hole, so any two hulls meet there without a gap. Where two modules touch, the wall is double.
- **Sockets:** its openings, below.

### Sockets

A socket is an opening in the hull on one face of one of the module's cells: a **Cell** in the footprint, a **Face**, a **Type** and, for a type with a side, a **Side**.
- **Types are assets** (`URafMegastructureSocketType`, in `Content/World/Megastructures/Sockets/`), one per kind of opening. A new kind is a new asset and modules modelled to it, with no code. The asset holds which faces its sockets may be on and whether they name a side:

  | Type | Faces | Hole | Side |
  |---|---|---|---|
  | `DA_Socket_Hatch` | walls | round, 2 m across, centered across the face, its bottom level with the floor | no |
  | `DA_Socket_Shaft` | `Up`, `Down` | round, 1 m across, centered on the face, climbed on a ladder | yes |
  | `DA_Socket_Square` | walls | square, 2.4 × 2.4 m, centered across the face, its bottom level with the floor, with a 20 cm collar | no |

  Every socket of a type has exactly that hole, so matching sockets meet without gaps. Each module's air reaches a little past the face at each socket, so neighbours' air overlaps through the hole (`Source/Raf/Water/README.md`).
- **Shafts have a side:** the edge their ladder stands at, one of the four wall faces, turned with the module.
  - The module below, with the `Up` socket, has the ladder: at the hole's Side edge, 45 cm from its center, from its floor to the cell's top. Its Raf Ladder's X points away from Side, and its **Height** is 400, the floor above. A climber hangs its capsule's radius plus 3 cm off the ladder, so `BP_ThirdPersonCharacter`'s 70 cm capsule climbs 8 cm clear of the rim on the ladder's side (tested 2026-12-06). The ladder's prompt reaches 140 cm, so players must be able to stand that close.
  - The module above, with the `Down` socket, has the landing and no ladder: its floor stays clear out to 1.1 m from the hole's center on the Side side, where climbers step off.
- **Square openings** keep the wall solid beside the hole, out to the cell's edge and up to the hole's top: door leaves slide into it with no modelled pocket (the user's call, 2026-12-07).

### Connecting

Two sockets connect when they're on the same face between neighbouring cells, facing opposite ways, with the same type and, for shafts, the same side once each is turned with its module, or with two types the insert on their face is an adapter for (`RafMegastructureGrid::Connect`). Every other face where two modules touch is a wall. A socket that faces a wall, another type, a shaft with another side, or nothing stays an open hole, the water's edge, unless the layout puts an insert in it.

### Layouts and inserts

- **Layout:** the modules of a modular megastructure: a module class each, the **Cell** its origin cell goes on, and its quarter **Turns**.
- **Inserts:** what stands in openings: a cell, a face, named from either side, and an insert class, a Blueprint based on `ARafMegastructureInsert`. An insert is a door, a panel that closes the opening, an adapter between two types, and later a window or a grate. Sockets decide what joins, and the insert fills the face between them, so modules need no variant per door. An insert can stand on an open socket too.
- **Placing an insert:** its root is on the face's center. On a wall, X points across the face away from the named cell, so naming the other side turns a door around; an adapter always faces from its **Type**'s side to its **Other Type**'s. On a floor or ceiling, up stays up and X points to the socket's Side. An insert stays inside its opening: within the hole, and within the type's collar on each side of the face, which every module of that type keeps clear. Door leaves are the exception: they slide into the walls beside a square hole.
- **Air:** inserts hold none. The modules' air overlaps through the hole, so a closed door changes nothing for walking or swimming. When flooding comes, a door is the opening that joins two volumes (`Source/Raf/Water/README.md`, Flooding).
- **Checks:** compiling or saving a Blueprint checks it (`IsDataValid`), and the server logs a layout's problems when the megastructure begins play.
  - A module: a footprint without (0,0,0) or with a cell twice, and a socket on a cell outside the footprint, on a face between two of its own cells, on the same face as another, on a face its type doesn't allow, with no Type, or a shaft whose Side isn't a wall face.
  - A layout: a module or insert with no class, two modules on one cell, no module on cell (0,0,0), two inserts on one face, and an insert on a face with no socket or whose sockets' types aren't its own. Sockets that meet without connecting are a warning. Left out of play: an entry with no class, a module with its origin on an earlier one's, a second insert on a face, and an insert that doesn't fit.
  - An insert with no Type.

### Spawning and state

- **Spawning:** the server spawns the modules when the megastructure begins play, then the inserts, each owned by the megastructure and attached to a replicated mount of its own, and destroys them with it. Clients and late joiners get them without the layout.
- **State:** a module's mount is named after its origin cell, so the megastructure's saved state keeps the module's under that name (`Module_-1_0_0.DoorToggle`, the airlock's door). An insert's is named after its face, the same from either side (`Insert_0_2_0_PosY`). Reordering either list keeps the state; moving a module or an insert drops it.
- **Saving:** a megastructure's state is its own SaveGame fields, its components' and those of the actors attached to it, keyed by mount (`URafSaveSubsystem::WriteActorState`). One the generator spawned registers with the world save (`RegisterSavedByOther`), and the generator keeps its state by region, brought up to date before every save (`Source/Raf/World/MegastructurePlan.md`, Saved by region). One placed in a level is saved by its Blueprint's Raf Save like any placed actor, its modules' state included; that Raf Save is left out on a copy the generator spawns.
- **Placed by hand:** a modular megastructure's Blueprint can be dragged into a level, outside the plan. Its modules spawn only in play; in the editor, its preview meshes stand in for them.
- **Dormancy:** megastructures, modules and inserts are dormant (`DORM_DormantAll`): each replicates once to each client, late joiners included, and then costs nothing until Force Net Update wakes it. Raf's toggles, interactables and inventories call it when they change, so only a Blueprint's own replicated variables need Force Net Update after.

### In the editor

- **Grid view:** a module's Blueprint viewport shows its cells as blue boxes and its sockets as white circles on their faces, with a line toward a shaft's side. A modular megastructure, in its Blueprint or placed in a level, shows its layout the same way, with its sockets green where they connect and red where they're open, and a yellow circle where an insert stands. Both draw over everything, only in the editor, on every placed megastructure, not only a selected one (the user's call, 2026-12-12). G hides them.
- **Preview meshes:** a modular megastructure in the editor also shows its modules' and inserts' static meshes where they'll stand. It copies the visible static meshes each part's own Blueprint adds, so one attached to a component its parent class adds shows without that component's offset. Its construction makes them as transient copies, never saved or copied into play, where the server spawns the parts.

### The greybox room

`ARafGreyboxRoom` is the generator's default Megastructure Class and the one the planned path is tested with (`Source/Raf/World/MegastructurePlan.md`). It's 12 × 6 × 3.6 m inside, like the test vehicle's, built from `/Engine/BasicShapes/Cube`, with a lamp and a sliding door 2 m wide in its back wall (the user's calls). The door starts closed; any player opens and closes it with Interact, and every player sees the same state. It's `NotPlaceable`.

## Making content

- **Making a module.** Create a Blueprint with parent **Raf Megastructure Module**, beside its meshes (`Content/World/Megastructures/<Kit>/`). Give its meshes the `BlockAll` preset, and add a Raf Air Volume whose shapes reach its connection holes, so neighbouring modules' air touches (`Source/Raf/Water/README.md`). Leave its components Movable, and don't give it a Raf Save. A replicated variable of its own needs Force Net Update after it changes (see Dormancy). Model it to the grid, root on the origin cell's floor center and hull inside its cells, and set its **Footprint** and **Sockets**: its viewport shows them against the mesh.
- **Making an insert.** Create a Blueprint with parent **Raf Megastructure Insert** and set its **Type** (and **Other Type** for an adapter). Model it to its opening, with its root on the face's center, 1 m over the floor, and X across the face; give its meshes `BlockAll`, and no air volume or Raf Save. Like a module's, its own replicated variables need Force Net Update after they change. A door works like the airlock's: a Raf Toggle Interactable and a Raf Toggle Mover that moves it (`Source/Raf/Interaction/README.md`).
- **Laying out a megastructure.** Create a Blueprint with parent **Raf Modular Megastructure**, fill its **Layout** and **Inserts**, and compile it to check them; the viewport shows the layout as you edit it. Give it a Raf Save if it will be placed in a level, with Save Transform off: a megastructure never moves, and a saved transform would undo moving it in the level.

## Testing

In the editor, without PIE: `Lvl_WorldGenTest`'s outpost shows its 12 modules' and 3 inserts' meshes and its grid, and moving it moves both; `BP_Greybox_Room`'s viewport shows its 4 cells and 4 white circles.

In PIE as a listen server with 2 players, in `Lvl_WorldGenTest`, which holds the test outpost (`Greybox.md`):
- `raf.World.DebugMegastructureGrid 1` draws each modular megastructure's layout in both windows: the same boxes and circles, green where two sockets connect and red where one is open, a yellow circle in each socket of a face with an insert, and on screen how many of its modules and inserts each window has.
- The outpost stands about 10 m above the vehicles: both players swim up and in through one of its open hatches, and both windows show the same modules. `raf.World.DebugMegastructureGrid 1` shows `12 of 12 modules and 3 of 3 inserts here, 22 of 31 sockets connected` in both.
- Walking through the room's hatch on the corridor's side goes on through the corridor and the T to the shaft, walking all the way. Just inside the shaft, the ladder stands with its back to the hatch: look at it for "climb ladder", press Interact and hold forward to climb through the hole and step off upstairs; the other window sees the climb. `raf.Water.List` in each window (`raf.Debug.ExecOn 0 …`, then `1`) lists an air volume for each module and each player in air, in the module it stands in. Walking out of an open hatch, or dropping through the lower shaft's floor hole, starts swimming.
- Walking through the room's `PosY` hatch goes through the adapter's round hole into the first square corridor, to the closed door: "open door" slides both leaves into the walls in both windows, stopping with their edges 10 cm out of the side panels, and "close door" slides them back. The second corridor ends at the panel, and nothing walks or swims through it.
- Walking through the room's hatch on the other side goes into the airlock, on the same floor level, to its closed outer door: "open door" swings it out in both windows, and walking out starts swimming.
- A client that leaves and joins again sees every module and insert, and the doors as they are. Stop PIE and play again: the airlock's door and the square door are as they were left in both windows.
- `raf.Debug.ExecOn 0 raf.World.TestMegastructureState` reports `passed`, with `Module_-1_0_0.DoorToggle` and `Insert_0_2_0_PosY.DoorToggle` among its keys.

## Not done yet

- **Generated layouts.** Layout and Inserts are set by hand. Generating them, and closing unused openings there, aren't built. Every machine will need the generated layout: replicate Layout and Inserts once (`COND_InitialOnly`, about 10 bytes an entry), or generate them on every machine from the seed.
- **Many parts.** Each module and insert is a replicated actor that a client receives when it joins: roughly 150–200 bytes with its mount (an estimate), so about half a second of a client's 100 KB/s for a 300-part megastructure. Dormancy takes only the steady cost. Their air volumes are no concern: water lookups are overlap queries. A generated megastructure may close dozens of openings with panels, each a part without state. Options, cheapest first:
  - a cull distance past Generation Radius plus a margin (600 m to 1 km) instead of always relevant, so clients keep only nearby megastructures; placed ones need it too
  - building parts without state (most modules, panels, adapters) on every machine from the layout, and replicating only parts with state: the biggest saving and the biggest change
- **One megastructure class.** Once the greybox room is retired (`Source/Raf/World/MegastructurePlan.md`), `ARafModularMegastructure` can fold into `ARafMegastructure`, with a `[CoreRedirects]` class redirect and `BP_TestOutpost` re-saved.
- **Its own debug variable.** The grid's debug view and the state test are still World's (`raf.World.DebugMegastructureGrid`, `raf.World.TestMegastructureState`); there's no `raf.Megastructures.Debug`.
- **Placement in the world** waits for the plan's next pass (`Source/Raf/World/MegastructurePlan.md`).
- **Vehicle docks.**
