# Outposts

Landmarks built from modules on a grid, with doors, panels and adapters in their openings. Where they stand in the world is the World system's outpost plan (`Source/Raf/World/OutpostPlan.md`), whose generator spawns and saves them. This folder includes nothing from World.

Outposts were called megastructures until 2026-12-13. `[CoreRedirects]` in `Config/DefaultEngine.ini` map the old C++ names.

Each kit of modules has a doc of its own. Read the one the task needs:
- `Greybox.md`: the greybox set, its inserts and the test outpost.
- `ResearchOutpost.md`: the airlock exit, the intersection, the dining hall, the cryo lab, the toilet room, the small sliding door, the double door, the square panel and the cryochamber.
- `Panels.md`: the shared material for walls of metal sheets with screws in their corners, for any kit.

These are the user's design decisions:
- outposts are built from modules, and each module holds its own air (2026-12-05)
- some modules will work with vehicles: they dock on certain modules only, left out of this first stage (2026-12-05 and 06)
- generated structures aren't "buildings": players will build by hand later, and that name is theirs (2026-12-05). They're outposts (2026-12-13).
- players will never extend outposts (2026-12-13)
- outposts are about 60 m across, 15 cells (2026-12-05)
- placement in the world comes later; until then outposts are treated apart from world generation (2026-12-08)
- layouts are set by hand, and many will be laid out by hand before generation fills them (2026-12-12)
- the grid is 4 m cubes and quarter turns, with every module on cells and no free placements (2026-12-05 and 06). Each cell reaches from 1 m under its floor to 3 m over it, so a wall hatch's center is its face's center (2026-12-06).
- socket types are data assets, and an opening no insert closes stays open (2026-12-06)
- wall hatches are round, 2 m across and walked through; floor hatches are round, 1 m across, with a ladder; two shaft sockets' sides must match (2026-12-06). The square opening is 2.4 × 2.4 m (2026-12-07).
- a wall with a socket is 20 cm thick (2026-12-18)
- doors, panels and adapters are inserts that stand in a face's opening, not kinds of socket. An adapter lets a module with a fixed opening join another type (2026-12-07).
- an outpost's Blueprint can also be placed in a level by hand (2026-12-06)
- outposts never move, so their modules are Static (2026-12-12)

## Files

| File | What it is |
|---|---|
| `RafOutpost` | `ARafOutpost`, the abstract base of outpost Blueprints: replicated and always relevant, with the plan's region it stands in. Its **Layout** lists the modules by grid cell and turn, and its **Inserts** what stands in their openings. `FRafPlacedLayout` places a layout on the grid once: the module in each cell, the sockets and insert on each face, the parts to spawn and what's wrong with the layout, for spawning, the preview, the check and the debug view. |
| `RafOutpostModule` | `ARafOutpostModule`, the abstract base of module Blueprints: a replicated actor that holds a module's meshes, collision and air volume, with its **Footprint** and **Sockets** on the grid. |
| `RafOutpostInsert` | `ARafOutpostInsert`, the abstract base of insert Blueprints: a replicated actor that stands in one face's opening, with the **Type** it fits and, for an adapter, the **Other Type**. |
| `RafOutpostPart` | `ARafOutpostPart`, the abstract base of modules and inserts: replicated wherever its outpost is, and dormant until its state changes. |
| `RafOutpostGrid` | `ERafGridFace`, `FRafOutpostSocket`, the socket type asset `URafOutpostSocketType`, and `RafOutpostGrid`'s turns, placements, faces, where an insert stands on a face, and `Connect`, the rule for which sockets join. |
| `RafOutpostGridView` | `URafOutpostGridViewComponent`, the editor-only `GridView` of modules and outposts, which draws their grid in editor viewports, and `FRafGridView`, the shapes it and the grid's debug view draw. |

The grid's debug view and the state test are World's console commands for now (`Source/Raf/World/RafWorldDebug.cpp`).

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Spawns an outpost's modules when it begins play, then its inserts, each attached to a replicated mount of its own, and destroys them with it. |
| Every machine | Has the layout, the Blueprint's or the level's, so it can place it on the grid (`PlaceLayout`) without the spawned modules. |
| Clients | Get the outpost, its modules and inserts, and their state through replication. An outpost is always relevant and its parts are relevant wherever it is, so late joiners get them too. Each reaches a client once and then sleeps until its state changes (see Dormancy). |

### The grid

- **Cells** are 4 m cubes (400 uu), the terrain's size though not aligned to its cells, numbered with integer `FIntVector`s in the outpost's own space. Cell (0,0,0) is centered on its origin in X and Y, with its floor, where players walk, at Z = 0. A cell's floor center is `Cell * 400`, and the cell reaches from 100 cm under its floor to 300 cm over it, which puts a wall hatch's center on its face's center.
- **Faces:** six per cell (`ERafGridFace`): `PosX`, `NegX`, `PosY`, `NegY`, `Up` and `Down`.
- **Turns** are quarter turns of yaw, 0 to 3. Nothing tilts, so cells stay boxes aligned with the outpost. A turn maps `PosX → PosY → NegX → NegY` and leaves `Up` and `Down` alone; a cell offset turns as `(X, Y) → (−Y, X)`.
- **Integers only:** footprints, sockets and placements are cells, faces and turns, so adjacency checks are exact. A transform is made only when a module spawns: `Location = Cell * 400`, `Yaw = Turns * 90`.

### Modules

A module class, a Blueprint based on `ARafOutpostModule`, says how it sits on the grid in its class defaults, so anything can read that without spawning it:
- **Footprint:** the cells it fills, relative to its origin cell (0,0,0), which must be one of them. A module can span several cells.
- **Pivot:** the Blueprint's root is the origin cell's floor center. Moving a pivot later means fixing every placement.
- **Hull inside the footprint:** walls, floor and ceiling stay inside the module's cells, so neighbours never overlap and each keeps its own air and pressure hull. At a socket the hull comes out to the face in a flat ring 20 cm wide around the hole, so any two hulls meet there without a gap. Where two modules touch, the wall is double.
- **Walls with sockets are 20 cm thick** at the opening, from the face inward, so a doorway between two modules is 40 cm through and one insert fits every opening of its type. The dining hall's door wall, 30 cm, is from before this rule.
- **Sockets:** its openings, below.

### Sockets

A socket is an opening in the hull on one face of one of the module's cells: a **Cell** in the footprint, a **Face**, a **Type** and, for a type with a side, a **Side**.
- **Types are assets** (`URafOutpostSocketType`, in `Content/Outposts/Sockets/`), one per kind of opening. A new kind is a new asset and modules modelled to it, with no code. The asset holds which faces its sockets may be on and whether they name a side:

  | Type | Faces | Hole | Side |
  |---|---|---|---|
  | `DA_Socket_Hatch` | walls | round, 2 m across, centered across the face, its bottom level with the floor | no |
  | `DA_Socket_Shaft` | `Up`, `Down` | round, 1 m across, centered on the face, climbed on a ladder | yes |
  | `DA_Socket_Square` | walls | square, 2.4 × 2.4 m, centered across the face, its bottom level with the floor, with a 20 cm collar | no |

  Every socket of a type has exactly that hole, so matching sockets meet without gaps. Each module's air reaches a little past the face at each socket, so neighbours' air overlaps through the hole (`Source/Raf/Water/README.md`).
- **Shafts have a side:** the edge their ladder stands at, one of the four wall faces, turned with the module.
  - The module below, with the `Up` socket, has the ladder: at the hole's Side edge, 45 cm from its center, from its floor to the cell's top. Its Raf Ladder's X points away from Side, and its **Height** is 400, the floor above. A climber hangs its capsule's radius plus 3 cm off the ladder, so `BP_Character`'s 70 cm capsule climbs 8 cm clear of the rim on the ladder's side (tested 2026-12-06). The ladder's prompt reaches 140 cm, so players must be able to stand that close.
  - The module above, with the `Down` socket, has the landing and no ladder: its floor stays clear out to 1.1 m from the hole's center on the Side side, where climbers step off.
- **Square openings** keep the wall solid beside the hole, out to the cell's edge and up to the hole's top: door leaves slide into it with no modelled pocket (the user's call, 2026-12-07).

### Connecting

Two sockets connect when they're on the same face between neighbouring cells, facing opposite ways, with the same type and, for shafts, the same side once each is turned with its module, or with two types the insert on their face is an adapter for (`RafOutpostGrid::Connect`). Every other face where two modules touch is a wall. A socket that faces a wall, another type, a shaft with another side, or nothing stays an open hole, the water's edge, unless the layout puts an insert in it.

### Layouts and inserts

- **Layout:** the modules of an outpost: a module class each, the **Cell** its origin cell goes on, and its quarter **Turns**.
- **Inserts:** what stands in openings: a cell, a face, named from either side, and an insert class, a Blueprint based on `ARafOutpostInsert`. An insert is a door, a panel that closes the opening, an adapter between two types, and later a window or a grate. Sockets decide what joins, and the insert fills the face between them, so modules need no variant per door. An insert can stand on an open socket too.
- **Placing an insert:** its root is on the face's center. On a wall, X points across the face away from the named cell, so naming the other side turns a door around; an adapter always faces from its **Type**'s side to its **Other Type**'s. On a floor or ceiling, up stays up and X points to the socket's Side. An insert stays inside its opening: within the hole, and within the type's collar on each side of the face, which every module of that type keeps clear. Door leaves are the exception: they slide into the walls beside a square hole. The research outpost's double door and square panel stand a little past the collar too: the door's frame 8 cm out of each wall, the panel's kick strip 4 cm (`ResearchOutpost.md`).
- **Air:** inserts hold none. The modules' air overlaps through the hole, so a closed door changes nothing for walking or swimming. When flooding comes, a door is the opening that joins two volumes (`Source/Raf/Water/README.md`, Flooding).
- **Checks:** compiling or saving a Blueprint checks it (`IsDataValid`), and the server logs a layout's problems when the outpost begins play.
  - A module: a footprint without (0,0,0) or with a cell twice, and a socket on a cell outside the footprint, on a face between two of its own cells, on the same face as another, on a face its type doesn't allow, with no Type, or a shaft whose Side isn't a wall face.
  - A layout: a module or insert with no class, two modules on one cell, two inserts on one face, an insert on a face with no socket or whose sockets' types aren't its own, and a module or insert with a Raf Save. Sockets that meet without connecting are a warning. Left out of play: an entry with no class, a module with its origin on an earlier one's, a second insert on a face, and an insert that doesn't fit.
  - An insert with no Type.

### Spawning and state

- **Spawning:** the server spawns the modules when the outpost begins play, then the inserts, each owned by the outpost and attached to a replicated mount of its own, and destroys them with it. Clients and late joiners get them without the layout.
- **State:** a module's mount is named after its origin cell, so the outpost's saved state keeps the module's under that name (`Module_-1_0_0.DoorToggle`, the airlock's door). An insert's is named after its face, the same from either side (`Insert_0_2_0_PosY`). Reordering either list keeps the state; moving a module or an insert drops it.
- **Saving:** an outpost's state is its own SaveGame fields, its components' and those of the actors attached to it, keyed by mount (`URafSaveSubsystem::WriteActorState`). One the generator spawned registers with the world save (`RegisterSavedByOther`), and the generator keeps its state by region, brought up to date before every save (`Source/Raf/World/OutpostPlan.md`, Saved by region). One placed in a level is saved by its own Raf Save (`Save`, without its transform) like any placed actor, its modules' state included; that Raf Save is left out on a copy the generator spawns.
- **Static:** an outpost's root, its mounts and its parts are Static, so characters stand on them as on level geometry. Only what moves is Movable, such as a door's leaf. A Static component attaches only under a Static one, and nothing moves it in play.
- **Placed by hand:** an outpost's Blueprint can be dragged into a level, outside the plan. Its modules spawn only in play; in the editor, its preview meshes stand in for them.
- **Dormancy:** outposts, modules and inserts are dormant (`DORM_DormantAll`): each replicates once to each client, late joiners included, and then costs nothing until Force Net Update wakes it. Raf's toggles, interactables and inventories call it when they change, so only a Blueprint's own replicated variables need Force Net Update after.

### In the editor

- **Grid view:** a module's Blueprint viewport shows its cells as blue boxes and its sockets as white circles on their faces, with a line toward a shaft's side. An outpost, in its Blueprint or placed in a level, shows its layout the same way, with its sockets green where they connect and red where they're open, and a yellow circle where an insert stands. Both draw over everything, only in the editor, on every placed outpost, not only a selected one (the user's call, 2026-12-12). G hides them.
- **Preview meshes:** an outpost in the editor also shows its modules' and inserts' static meshes where they'll stand. It copies the visible static meshes each part's own Blueprint adds, so one attached to a component its parent class adds shows without that component's offset, and child actors, such as the cryo lab's cryochambers, don't show. Its construction makes them as transient copies, never saved or copied into play, where the server spawns the parts.

## Making content

- **Making a module.** Create a Blueprint with parent **Raf Outpost Module** in its kit's folder (`Content/Outposts/<Kit>/`), with its meshes, materials and textures in a folder named after the model beside it (`ResearchOutpost/AirlockExit/`). Give its meshes the `BlockAll` preset, and add a Raf Air Volume whose shapes reach its connection holes, so neighbouring modules' air touches (`Source/Raf/Water/README.md`). Set its components' Mobility to Static, all but what moves, such as a door with what's attached to it, and don't give it a Raf Save. A replicated variable of its own needs Force Net Update after it changes (see Dormancy). Furniture with a Blueprint of its own goes in as a Child Actor component of a class that doesn't replicate, so every machine spawns its own copy (the cryo lab's cryochambers). Model it to the grid, root on the origin cell's floor center and hull inside its cells, and set its **Footprint** and **Sockets**: its viewport shows them against the mesh. Walls of flat metal sheets take the shared panel material (`Panels.md`) instead of a bake of their own.
- **Making an insert.** Create a Blueprint with parent **Raf Outpost Insert** and set its **Type** (and **Other Type** for an adapter). Model it to its opening, with its root on the face's center, 1 m over the floor, and X across the face; give its meshes `BlockAll`, and no air volume or Raf Save. Its components are Static too, all but the leaves a Raf Toggle Mover moves. Like a module's, its own replicated variables need Force Net Update after they change. A door works like the airlock's: a Raf Toggle Interactable and a Raf Toggle Mover that moves it (`Source/Raf/Interaction/README.md`).
- **Laying out an outpost.** Create a Blueprint with parent **Raf Outpost**, fill its **Layout** and **Inserts**, and compile it to check them; the viewport shows the layout as you edit it. Placed in a level, it saves itself.

## Testing

In the editor, without PIE: `Lvl_WorldGenTest`'s outpost shows its 17 modules' and 8 inserts' meshes and its grid, and moving it moves both; `BP_Greybox_Room`'s viewport shows its 4 cells and 4 white circles.

In PIE as a listen server with 2 players, in `Lvl_WorldGenTest`, which holds the test outpost (`Greybox.md`):
- `raf.World.DebugOutpostGrid 1` draws each outpost's layout in both windows: the same boxes and circles, green where two sockets connect and red where one is open, a yellow circle in each socket of a face with an insert, and on screen how many of its modules and inserts each window has.
- The outpost stands about 10 m above the vehicles: both players swim up and in through one of its open hatches, and both windows show the same modules. `raf.World.DebugOutpostGrid 1` shows `17 of 17 modules and 8 of 8 inserts here, 32 of 41 sockets connected` in both.
- Walking through the room's hatch on the corridor's side goes on through the corridor and the T to the shaft, walking all the way. Just inside the shaft, the ladder stands with its back to the hatch: look at it for "climb ladder", press Interact and hold forward to climb through the hole and step off upstairs; the other window sees the climb. `raf.Water.List` in each window (`raf.Debug.ExecOn 0 …`, then `1`) lists an air volume for each module and each player in air, in the module it stands in. Walking out of an open hatch, or dropping through the lower shaft's floor hole, starts swimming.
- Walking through the room's `PosY` hatch goes through the adapter's round hole into the first square corridor, to the closed small door (`ResearchOutpost.md`): "open door" slides its leaf into the wall in both windows, and "close door" slides it back. The second corridor ends at another small door, into the dining hall: walking in stays in air, and the booths, tables, kitchen unit, coffee machines and bins block.
- Out through the intersection's `NegY` hatch, past the adapter and two square corridors, the double door opens into the cryo lab (`Greybox.md`): "open door" slides both leaves into the walls in both windows, and "close door" slides them back. Walking in stays in air, and both windows show its four cryochambers, desks, drawer units and chairs, which block. The two openings in its far end wall are plain wall, which blocks.
- Beside the cryo lab's entrance, another double door opens the same way into the toilet room (`ResearchOutpost.md`). Walking in stays in air (`raf.Water.List` names `BP_ResearchOutpost_ToiletRoom_C`'s volume), each stall's "open door" slides its leaf into the front wall in both windows and "close door" slides it back, walking into an open stall works, and the closed leaves, the stalls' front wall and partitions, the walls and the window block.
- Walking through the room's hatch on the other side goes into the airlock, on the same floor level, to its closed outer door: "open door" swings it out in both windows, and walking out starts swimming.
- A client that leaves and joins again sees every module and insert, and the doors as they are. Stop PIE and play again: the airlock's door, the small doors, the double doors and the stall doors are as they were left in both windows.
- `raf.Debug.ExecOn 0 raf.World.TestOutpostState` reports `passed`, with `Module_-1_0_0.DoorToggle`, `Insert_0_2_0_PosY.DoorToggle`, `Insert_0_3_0_PosY.DoorToggle`, `Insert_1_-6_0_PosY.DoorToggle`, `Insert_-1_-6_0_PosY.DoorToggle`, `Module_-1_-5_0.StallDoor1Toggle` and `Module_-1_-5_0.StallDoor2Toggle` among its keys.

## Not done yet

- **Generated layouts.** Layout and Inserts are set by hand. Generating them, and closing unused openings there, aren't built. Every machine will need the generated layout: replicate Layout and Inserts once (`COND_InitialOnly`, about 10 bytes an entry), or generate them on every machine from the seed.
- **Many parts.** Each module and insert is a replicated actor that a client receives when it joins: roughly 150–200 bytes with its mount (an estimate), so about half a second of a client's 100 KB/s for a 300-part outpost. Dormancy takes only the steady cost. Their air volumes are no concern: water lookups are overlap queries. A generated outpost may close dozens of openings with panels, each a part without state. Options, cheapest first:
  - a cull distance past Generation Radius plus a margin (600 m to 1 km) instead of always relevant, so clients keep only nearby outposts; placed ones need it too
  - building parts without state (most modules, panels, adapters) on every machine from the layout, and replicating only parts with state: the biggest saving and the biggest change
- **Its own debug variable.** The grid's debug view and the state test are still World's (`raf.World.DebugOutpostGrid`, `raf.World.TestOutpostState`); there's no `raf.Outposts.Debug`.
- **Placement in the world** waits for the plan's next pass (`Source/Raf/World/OutpostPlan.md`).
- **Vehicle docks.**
