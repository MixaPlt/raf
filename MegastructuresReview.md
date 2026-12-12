# Megastructure modules review (2026-12-08)

Scope: the modular megastructure code (`RafMegastructureGrid`, `RafMegastructureModule`, `RafMegastructureInsert`, `RafModularMegastructure`), what it stands on (`RafMegastructure`, the plan's room clearance, the generator's spawning and state, the save's keys for attached actors, the grid debug view and the state test), `Megastructures.md`, `MegastructureGrid.md`, the World rules and the greybox set's Blender script. Looked at ahead of more module types, 60 m megastructures and generated layouts. Two independent reads, merged; engine behaviour checked in the UE 5.8 source.

## In short

The grid code is small (880 lines with headers) and sound: integers only, one `Connect` rule, thorough `IsDataValid`. Two real problems: module state is keyed by list index, and the plan's placement rule can't fit a 60 m megastructure, which waits for placement in the world (see Decisions). The rest is cost that grows with size: grid bookkeeping written three times, every module and insert a replicated actor that's always awake, doors rebuilt in each Blueprint, no editor feedback, and about 7,000 words of docs that every module session reads.

## Status

1, 2, 4 and 9's cut are done in [MixaPlt/raf#5](https://github.com/MixaPlt/raf/pull/5), and 6 in [MixaPlt/raf#6](https://github.com/MixaPlt/raf/pull/6) (`URafToggleMoverComponent`), tested in two-player PIE. 9's move is done in [MixaPlt/raf#11](https://github.com/MixaPlt/raf/pull/11). 3 and the small fixes are done in [MixaPlt/raf#12](https://github.com/MixaPlt/raf/pull/12) (`ARafMegastructurePart`), and checked headless with 1, 2 and 4: a listen server and two clients on `Lvl_WorldGenTest` get every module and insert and the doors' state, late joiners too, and the state test passes. Not yet tested in PIE. 8 is done in [MixaPlt/raf#13](https://github.com/MixaPlt/raf/pull/13): the module and layout views, with preview meshes; its smaller options, Footprint as a box and generated air, are left out. 5, 7 and the generator's part of 10 wait for placement (see Decisions).

## Fix before scaling

### 1. One grid model instead of three copies

- Placing every module's cells and sockets on the megastructure's grid is written three times: `GatherSockets` ([RafModularMegastructure.cpp:175](Source/Raf/Megastructures/RafModularMegastructure.cpp:175)), `IsDataValid` ([:196](Source/Raf/Megastructures/RafModularMegastructure.cpp:196)) and `DrawMegastructureGrid` ([RafWorldDebug.cpp:541](Source/Raf/World/RafWorldDebug.cpp:541)). The Near/Far/`Fits` block is copied too ([:127](Source/Raf/Megastructures/RafModularMegastructure.cpp:127), [:254](Source/Raf/Megastructures/RafModularMegastructure.cpp:254)). Generation will need all of it again.
- The debug view reads each module's cell and turn back from its transform, and each insert's face from its position rounded to whole cm ([RafWorldDebug.cpp:491](Source/Raf/World/RafWorldDebug.cpp:491)). Then, every frame, it checks every socket against every other ([:560](Source/Raf/World/RafWorldDebug.cpp:560)): quadratic, so it slows down with a hundred-module megastructure.
- It does that because "only the server holds the layout", as the grid's design doc said. But clients have it: a layout is the Blueprint's class defaults, or the placed instance's, which clients load too.
- **Fix:** one builder in `RafMegastructureGrid`, run once from Layout and Inserts. It returns cell → module and face → (its two sockets, its insert), keyed the way insert mount names are. Spawning, validation and the debug view all use it, and the view reads Layout on every machine. To keep checking replication, the view counts the module actors present against the layout.
- Goes away: `FindSocket`, `GatherSockets`, two gathering loops, the repeated CDO lookups, the transform and position round trips, the quadratic checks, and the view's own `GetCellCenter`. The checks also become callable outside `WITH_EDITOR`, which layouts filled at runtime will need.
- Later, when generation fills layouts on the server, replicate Layout and Inserts once (`COND_InitialOnly`, about 10 bytes an entry), or generate them on every machine from the seed.
- Cost: C++ and a doc line. The view stops drawing a module placed in a level without a megastructure; none has been since the standalone airlock went (b8589d3).

### 2. Module state is keyed by list index

- A module's mount, which names its saved state, is `Module_<index>` ([RafModularMegastructure.cpp:91](Source/Raf/Megastructures/RafModularMegastructure.cpp:91)). Adding, removing or reordering a Layout entry hands state to other modules. So will any generator change that reorders its output: an open airlock door's state lands silently on whichever module now has that index.
- Inserts already avoid this: their mount is named after the face (`Insert_0_2_0_PosY`).
- **Fix:** name module mounts after their origin cell, `Module_0_2_0`. Modules can't share a cell, so names stay unique.
- Cost: saved worlds lose their module state once (the airlock door in `PIE_Lvl_WorldGenTest`). The reordering caveat leaves the code, docs and rules.

### 3. Every module and insert is always awake

- Each is a replicated actor ([RafMegastructureModule.cpp:16](Source/Raf/Megastructures/RafMegastructureModule.cpp:16)) on a replicated mount, relevant through its megastructure, which is always relevant ([RafMegastructure.cpp:14](Source/Raf/Megastructures/RafMegastructure.cpp:14)) and never removed. Nothing in Raf uses dormancy, and push model is off, so the server compares every part and every mount once a second for every client. A 15-cell megastructure will likely hold a hundred or more parts, more once generation closes open sockets with panels.
- **Fix:** `NetDormancy = DORM_DormantAll` on modules, inserts and the megastructure, which carries the mounts. Each still replicates once to each client, late joiners included (dormancy is per connection), and then costs nothing until it changes. Doors keep working: `SetIsOn` calls `ForceNetUpdate` ([RafToggleInteractableComponent.cpp:27](Source/Raf/Interaction/RafToggleInteractableComponent.cpp:27)), as `NotifyStateChanged` does, and `ForceNetUpdate` flushes dormancy. Not `DORM_Initial`: a placed outpost's runtime mounts would never reach clients.
- Rule for module and insert Blueprints: change replicated state through a toggle, or call Force Net Update after.
- Cost: three lines and a rules line, then a PIE pass: doors, late join, reload. Dormancy doesn't shrink the first send; see 10.

### 4. The state test skips modular megastructures

- `raf.World.TestMegastructureState` spawns Megastructure Class or the greybox room ([RafWorldDebug.cpp:1915](Source/Raf/World/RafWorldDebug.cpp:1915)) and gathers toggles only from the megastructures' own components ([:1961](Source/Raf/World/RafWorldDebug.cpp:1961)), so a modular class reports `skipped`. Module and insert state, keyed by the mounts of 2, is tested only by stopping and replaying PIE.
- **Fix:** gather toggles from attached actors too, and take an optional class to test. About 10 lines.
- Cost: the expected keys in the test plan change.

## 5. The plan can't place a 60 m megastructure

Deferred with placement in the world (see Decisions), and kept here for that work.

- A cell takes a room only where its point is `RoomClearance` from every face: the pocket's half diagonal times the bend's worst stretch, plus how far tunnel walls reach, plus a margin ([RafMegastructurePlan.cpp:93](Source/Raf/World/RafMegastructurePlan.cpp:93)). When that exceeds half the cell's smaller side, the plan turns itself off ([:99](Source/Raf/World/RafMegastructurePlan.cpp:99)).
- With `BP_WorldGenerator`'s settings (the docs' figures): 116 m for today's 21 × 15 × 9 m pocket, against a ceiling of 143 m (half a 286 m cell). A 60 × 60 × 12 m megastructure needs about 190 m, so no cell qualifies. The ceiling allows a pocket about 30 m across at most, and fewer cells qualify the nearer a pocket gets to it.
- So "pockets per type" (Not done yet) isn't only bookkeeping: before modular megastructures spawn from the plan, the rule itself has to change. Options: fade the bend out around a room's cell (stretch about 1), taller cells in megastructure regions, smaller megastructures, or let megastructures meet tunnels and walls. Each kind's pocket then comes from its layout's cell bounds.
- Cost: a generation change, so a `GeneratorVersion` bump, new hash baselines, and saved worlds reshape. Its own design pass; the user's call.

## Approach changes worth making

### 6. Doors are rebuilt in every Blueprint

- Modules and inserts can't tick ([RafMegastructureModule.cpp:12](Source/Raf/Megastructures/RafMegastructureModule.cpp:12)), so the airlock and the square door each step their motion with a looping timer in their event graph (`SwingDoor` and `StepDoor`, `SlideDoor` and `StepDoor`). The greybox room's and test vehicle's doors jump, in C++. Four doors, three implementations, and every new door adds a graph.
- **Fix:** one door component that moves the components it lists between closed and open relative transforms over a time, following a toggle. It snaps at BeginPlay and ticks only while moving (a component ticks even when its actor can't). A new door is then data, and vehicles can use it too.
- Cost: a new component (Interaction); the two door Blueprints are rebuilt on it. How doors move stays the user's call.
- Started in its own session on 2026-12-08.

### 7. Retire the greybox room, then merge the two megastructure classes

- `ARafGreyboxRoom` is the C++ default Megastructure Class ([RafWorldGenerator.cpp:48](Source/Raf/World/RafWorldGenerator.cpp:48)) and the only planned megastructure the tests use: three manual steps set it on `BP_WorldGenerator`, `GoToMegastructure` faces "where the greybox room's door is" ([RafWorldDebug.cpp:1860](Source/Raf/World/RafWorldDebug.cpp:1860)), and the state test falls back to it. Real megastructures are modular (the user's call, 2026-12-05).
- **Fix:** test the planned path with a small modular Blueprint, make the C++ default None and delete `ARafGreyboxRoom`. Then fold `ARafModularMegastructure` into `ARafMegastructure`, with a `[CoreRedirects]` class redirect, and re-save `BP_TestOutpost`.
- Cost: about 200 lines of C++, the greybox room's doc sections and three test steps go; those tests then need assets, and saved greybox door states are dropped with a warning. Keeping it as the default is a recorded call (2026-12-06), so this is the user's.
- Deferred with placement: the greybox room is the generator's test megastructure, and nothing else exercises the planned path.

### 8. No editor feedback for modules or layouts

- A module's Footprint and Sockets are typed into Details (18 cells for a 3 × 3 × 2 module), checked on compile, and seen only in PIE. Nothing checks them against the mesh. A layout is typed the same way, and its modules "appear only in play". Fine for 12 modules; slow and error-prone for a hundred.
- **Fix:** draw the grid in the editor from the model of 1: a module's cells and sockets in its Blueprint viewport, and a megastructure's layout in the level, with sockets green or red and inserts marked. For meshes too, a placed megastructure can add transient preview meshes in editor worlds, copied from each module class's default components (`AActor::GetActorClassDefaultComponents`), without spawning anything. That's much cheaper than Child Actor components.
- Smaller options:
  - Footprint as a box (min and max cell) instead of a list. Every module so far is a box. But it changes a reflected property in all eight module Blueprints, and an L-shaped room would become two modules with a double wall between them.
  - Air generated from Footprint and Sockets for box-shaped modules: a box per cell and a stub out of each socket. That suits the greybox set; the kit's round modules keep hand-made air.
- The greybox set's cells and openings exist twice, in the Blender script's `MODULES` table (`build_greybox_modules.py`) and in each Blueprint. The hand-modelled kit doesn't use the table, so this stays small unless the greybox set grows.
- Cost: 100–200 lines. Worth it before laying out many by hand; less so if generation comes first.

### 9. Megastructures apart from world generation

The user's direction (see Decisions). In code it's a small cut, then a move.
- **The ties.** `ARafMegastructure` reaches into the generator twice:
  - Its BeginPlay checks that the plan has a room in its region ([RafMegastructure.cpp:59](Source/Raf/Megastructures/RafMegastructure.cpp:59)). That check can't fail: only the generator marks a megastructure planned, right after making the same check itself ([RafWorldGenerator.cpp:356](Source/Raf/World/RafWorldGenerator.cpp:356)).
  - `NotifyStateChanged` calls the generator's `StoreMegastructureState` ([RafMegastructure.cpp:89](Source/Raf/Megastructures/RafMegastructure.cpp:89)).
  - It also carries the generator's save struct, `FRafMegastructureState`, with `WriteState` and `ReadState`, which only wrap the save's `WriteActorState` and `ReadActorState`.
- **Cut:**
  - delete the dead check;
  - let `NotifyStateChanged` broadcast a delegate, which the generator binds when it spawns a megastructure;
  - move `FRafMegastructureState` to the generator, which calls the save directly.
  The megastructure code then knows Save and nothing of World. The struct keeps its name, so saves still load.
- **Move:** `Source/Raf/Megastructures/` with the actors, modules, inserts and grid, a README and its own rules file. Today megastructures take 446 words of the World rules, which load for every terrain edit, and a module session loads all of terrain's rules; the two docs it must read are 6,800 words.
  - The plan layer stays in World, renamed from `FRafMegastructures`, one letter from `ARafMegastructure`, to `FRafMegastructurePlan`.
  - Its rooms become sites: "room" now means a planned spot, `ARafGreyboxRoom` and the `BP_Greybox_Room` module. Not done with the move: "sites" already means the cave sites (`FRafCaveSites`), and the greybox room goes with placement (7), so the name waits for that work.
- **Docs:** `MegastructureGrid.md` is a design whose plan is built. Fold its reference parts (grid, sockets, connecting, inserts) into the README and drop the history (the Was/Becomes table, the Building steps). Move each kit's details (airlock, intersection, greybox set) to a doc of its own, as `VehicleStyle.md` is.
- Cost: the cut is a few dozen lines in two classes. The move is file moves, an include path, links in other READMEs and a line in AGENTS.md, with no assets or saves changed: a large mechanical diff, best alone, once 6 has landed.

## 10. User calls that cost at scale

- **Always relevant, never removed during play, all spawned again at load.** Fine for one room per 2 km. With a hundred parts per megastructure, they pile up on every machine for the session, a load spawns every one at once, and a joining client receives all of them. Dormancy (3) removes the steady cost, not the first send: roughly 150–200 bytes a part with its mount (an estimate), so about half a second of a client's 100 KB/s for each 300-part megastructure. Options, cheapest first:
  - (a) A cull distance past Generation Radius plus margin (600 m to 1 km) instead of always relevant: clients keep only nearby megastructures, and no hall shows empty. Placed megastructures need it too, so it needn't wait for placement.
  - (b) Spawn megastructures only near players, at load too. The region save already supports it. But a drop on a floor that isn't there yet waits 15 s for ground, then falls, so Save would first need drops to wait for their region. Waits for placement.
  - (c) Build stateless parts (most modules, panels, adapters) on every machine from the layout, and replicate only parts with state. Biggest saving, biggest change.
- **Saved worlds keep only the seed.** Once layouts are generated, any change to generation or to a module's footprint re-lays every saved megastructure: state lands elsewhere (less so with 2) and saved players can end up inside walls. Keeping each generated layout in its region's state (a few KB) would keep their shape, against the recorded call that a saved world gets the current class.
- **One Megastructure Class per world.** Generation needs a choice per region. Waits for placement.
- **Unused openings stay open; closing one takes an insert.** A generated megastructure may close dozens with panels, each a replicated actor that carries no state: candidates for (c).
- **Layouts by hand.** Fine as test fixtures. Don't hand-build many before 8.

## Small fixes

- `SpawnModules` and `SpawnInserts` repeat the mount, the spawn parameters, the spawn and the attach ([RafModularMegastructure.cpp:88](Source/Raf/Megastructures/RafModularMegastructure.cpp:88), [:153](Source/Raf/Megastructures/RafModularMegastructure.cpp:153)): one helper, and one list for `EndPlay`.
- The module and insert constructors are the same ([RafMegastructureModule.cpp:10](Source/Raf/Megastructures/RafMegastructureModule.cpp:10), [RafMegastructureInsert.cpp:11](Source/Raf/Megastructures/RafMegastructureInsert.cpp:11)). An abstract base for both would hold them and the dormancy of 3; Blueprints don't notice a new grandparent.
- `EndPlay` destroys the parts only when the megastructure is destroyed ([RafModularMegastructure.cpp:54](Source/Raf/Megastructures/RafModularMegastructure.cpp:54)). A placed one in a streamed level would leave them behind and spawn a second set when it streams back. Latent: `Lvl_WorldGenTest` doesn't stream.
- `BP_TestOutpost`'s Raf Save seems to keep Save Transform on, its default ([RafSaveComponent.h:42](Source/Raf/Save/RafSaveComponent.h:42)), so moving the outpost in the level is undone when a PIE world continues ([RafSaveSubsystem.cpp:1117](Source/Raf/Save/RafSaveSubsystem.cpp:1117)). Megastructures never move: untick it, and say so in Making content. Inferred from the asset's older copy.
- A wrong comment, left as it is: [RafMegastructure.h:91](Source/Raf/Megastructures/RafMegastructure.h:91) says BeginPlay checks that the megastructure fits its pocket. It only checks that the plan has a room there; the fit check has been off since 2026-12-05.

## Keep

- The integer grid, quarter turns and the one `Connect` rule.
- Footprint and Sockets in class defaults, readable without spawning.
- Inserts owning the face, with face-named mounts, and adapters.
- `IsDataValid` on modules and layouts.
- Each module's hull inside its cells, with its own air. Water lookups are overlap queries, so thousands of air volumes are fine.
- Modules and inserts as server-spawned replicated actors, for now: interactables need replicated owners, and dormancy takes the steady cost. 10 (c) is the next step if the first send becomes the problem.

## Not verified

- The editor was closed, so no Blueprint was opened: the door graphs and module setups come from the docs, and `BP_TestOutpost`'s Save Transform from its older copy.
- Nothing was profiled. Network costs come from the engine's code paths, and the part counts and bytes are estimates.
- The clearance figures use the docs' `BP_WorldGenerator` values, not the asset.
- The Mac's main checkout is two commits behind master and lacks the inserts' assets, so the Blender script read was its older copy.

## Suggested order

1. 1, 2 and 4 together, with 9's cut: C++ and docs, one save key change. Done.
2. 6, in its own session. Done.
3. 9's move, once 6 has landed, so 3, the small fixes and 8 write their docs once, in the new folder. Done on this branch.
4. 3, with a PIE pass, and the small fixes. Done, checked headless.
5. 8, before laying out many modules by hand. Done.
6. 5, 7 and the generator's part of 10, with placement in the world.

## Decisions (the user's calls)

- **Placement in the world comes later** (2026-12-08). Until then, megastructures are treated apart from world generation. 5, 7 and the generator's part of 10 wait for that work: spawning near players, bringing every megastructure back at load, and one class per world.
- **Layouts by hand first** (2026-12-12). Many megastructures will be laid out by hand before layouts are generated, so 8 comes in full: the module view, and the layout view with preview meshes.
- **The grid view shows on every placed megastructure** (2026-12-12), not only a selected one.
