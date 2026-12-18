---
paths:
  - "Source/Raf/Outposts/**"
  - "Source/Raf/World/RafWorldGenerator.*"
  - "Source/Raf/World/RafWorldDebug.*"
---

# Outposts

- **The user's calls:**
  - Generated structures are outposts (2026-12-13), and players will never extend them (2026-12-13). Players will build by hand later, so nothing generated is named `Building` (2026-12-05).
  - Outposts are built from modules, each with its own air volume, and some modules will work with vehicles (2026-12-05).
  - Placement in the world comes later; until then outposts are treated apart from world generation (2026-12-08). Layouts are set by hand, and many will be before generation fills them (2026-12-12).
  - The grid is 4 m cells, quarter turns and integers only, with every module on cells. Each cell reaches from 1 m under its floor to 3 m over it, so a wall hatch's center is its face's center (2026-12-06). Socket types are data assets, and an opening no insert closes stays open (2026-12-06).
  - Outposts never move, so their modules are Static (2026-12-12).
  - Inserts stand in one face's opening each: doors, panels and adapters between two types (2026-12-07). Door leaves slide into the walls beside a square opening, which every square module keeps solid (2026-12-07).
  - A wall with a socket is 20 cm thick at the opening, from the cell's face inward (2026-12-18).
  - Walls of metal sheets with screws in their corners take one shared material instead of a bake per model: domed bolts with no washer, a thin dark seam gap and a slight shade per panel, with dark, matte bolts only in the corners (2026-12-16).
- **Docs:** the README has the grid, sockets, inserts and state, `Greybox.md` and `ResearchOutpost.md` each kit, and `Panels.md` the shared panel material. Read the README before outpost or module work, and a kit's doc before changing its modules. Where outposts stand, and how the generator spawns and saves them, is World's (`Source/Raf/World/OutpostPlan.md`).
- **Old name:** outposts were megastructures until 2026-12-13. `[CoreRedirects]` map the old C++ names: keep those entries.
- **Assets** are in `Content/Outposts/`: socket types in `Sockets/`, `BP_TestOutpost`, the shared panel material in `Panel/`, and a folder per kit. A kit's folder holds its Blueprints, with each model's meshes, materials and textures in a folder named after it beside them (`ResearchOutpost/AirlockExit/`); the greybox kit, built by one script, keeps its meshes beside its Blueprints.
- **Apart from World:** this folder includes nothing from World. The generator keeps each outpost's state, brought up to date before every save.
- **Outposts** (`ARafOutpost`, `Abstract`) are replicated and always relevant. An outpost's Blueprint can also be placed in a level by hand, where its `Save` (a Raf Save, without its transform) saves it.
- **Layouts:** `ARafOutpost`'s **Layout** lists module classes with a grid cell and quarter turns each, and its **Inserts** insert classes by cell and face. A module's class defaults hold its Footprint and Sockets, and `RafOutpostGrid::Connect` is the one rule for which sockets join: the same type, or two types the insert on their face is an adapter for. `FRafPlacedLayout` places a layout on the grid once: the parts to spawn and what's wrong with it, for spawning, the editor's preview, the check and the debug view. Layout rules go only there. Every machine has the layout.
- **Parts:** the server spawns each module (a Blueprint based on `ARafOutpostModule`) and insert (`ARafOutpostInsert`), both `ARafOutpostPart`s, replicated and owned by the outpost, on a replicated mount of its own. A module holds its meshes (`BlockAll`), its own Raf Air Volume and no Raf Save; an insert has no air volume or Raf Save. Furniture with a Blueprint of its own is a child actor of a class that doesn't replicate, so every machine spawns its own copy: giving one state means making its class replicate. The layout check reports a part with a Raf Save.
- **Static:** roots, mounts and the components of modules and inserts are Static; only what a Raf Toggle Mover moves, such as a door's leaf, and what's attached to it are Movable. A Static component can't attach under a Movable one, and can't be moved in play.
- **State keys:** a module's mount is named after its origin cell (`Module_<x>_<y>_<z>`) and an insert's after its face (`Insert_<cell>_<face>`, the same from either side). Saves find state by those names, so moving a module or an insert drops its state.
- **Dormancy:** outposts, modules and inserts are `DORM_DormantAll`, so after a client has them, a change reaches it only after Force Net Update. Raf's toggles (Set Is On), interactables (Set Interaction Enabled) and inventories (every change) call it; anything else that changes their replicated state, such as a Blueprint variable, calls it after. Not `DORM_Initial`: a placed outpost's mounts are made at play.
- **Editor views:** modules and outposts carry an editor-only `GridView` (`URafOutpostGridViewComponent`) that draws their grid in editor viewports, on every placed one, not only when selected (the user's call, 2026-12-12), and an outpost's construction adds preview copies of its parts' static meshes in editor worlds: transient and `RF_DuplicateTransient`, so they're never saved or copied into PIE. `FRafGridView` works out the grid's shapes for the views and the debug view.
- **Debug:** the grid view (`raf.World.DebugOutpostGrid`) and the state test (`raf.World.TestOutpostState`) are in `Source/Raf/World/RafWorldDebug.cpp` for now.
