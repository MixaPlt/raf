---
paths:
  - "Source/Raf/Megastructures/**"
  - "Source/Raf/World/RafWorldGenerator.*"
  - "Source/Raf/World/RafWorldDebug.*"
---

# Megastructures

- **The user's calls:**
  - Megastructures are built from modules, each with its own air volume, and some modules will work with vehicles (2026-12-05). Players will build by hand later, so nothing generated is named `Building` (2026-12-05).
  - Placement in the world comes later; until then megastructures are treated apart from world generation (2026-12-08). Layouts are set by hand, and many will be before generation fills them (2026-12-12).
  - The grid is 4 m cells, quarter turns and integers only, with every module on cells. Each cell reaches from 1 m under its floor to 3 m over it, so a wall hatch's center is its face's center (2026-12-06). Socket types are data assets, and an opening no insert closes stays open (2026-12-06).
  - Megastructures never move, so their modules are Static (2026-12-12).
  - Inserts stand in one face's opening each: doors, panels and adapters between two types (2026-12-07). Door leaves slide into the walls beside a square opening, which every square module keeps solid (2026-12-07).
- **Docs:** the README has the grid, sockets, inserts and state, and `Greybox.md` and `ResearchOutpost.md` each kit. Read the README before megastructure or module work, and a kit's doc before changing its modules. Where megastructures stand, and how the generator spawns and saves them, is World's (`Source/Raf/World/MegastructurePlan.md`).
- **Apart from World:** this folder includes nothing from World. The generator keeps each megastructure's state, brought up to date before every save.
- **Megastructures** (`ARafMegastructure`, `Abstract`) are replicated and always relevant. A modular megastructure's Blueprint can also be placed in a level by hand, where its own Raf Save saves it.
- **Layouts:** `ARafModularMegastructure`'s **Layout** lists module classes with a grid cell and quarter turns each, and its **Inserts** insert classes by cell and face. A module's class defaults hold its Footprint and Sockets, and `RafMegastructureGrid::Connect` is the one rule for which sockets join: the same type, or two types the insert on their face is an adapter for. `FRafPlacedLayout` places a layout on the grid once: the parts to spawn and what's wrong with it, for spawning, the editor's preview, the check and the debug view. Layout rules go only there. Every machine has the layout.
- **Parts:** the server spawns each module (a Blueprint based on `ARafMegastructureModule`) and insert (`ARafMegastructureInsert`), both `ARafMegastructurePart`s, replicated and owned by the megastructure, on a replicated mount of its own. A module holds its meshes (`BlockAll`), its own Raf Air Volume and no Raf Save; an insert has no air volume or Raf Save.
- **Static:** roots, mounts and the components of modules and inserts are Static; only what a Raf Toggle Mover moves, such as a door's leaf, and what's attached to it are Movable. A Static component can't attach under a Movable one, and can't be moved in play.
- **State keys:** a module's mount is named after its origin cell (`Module_<x>_<y>_<z>`) and an insert's after its face (`Insert_<cell>_<face>`, the same from either side). Saves find state by those names, so moving a module or an insert drops its state.
- **Dormancy:** megastructures, modules and inserts are `DORM_DormantAll`, so after a client has them, a change reaches it only after Force Net Update. Raf's toggles (Set Is On), interactables (Set Interaction Enabled) and inventories (every change) call it; anything else that changes their replicated state, such as a Blueprint variable, calls it after. Not `DORM_Initial`: a placed megastructure's mounts are made at play.
- **Editor views:** modules and modular megastructures carry an editor-only `GridView` (`URafMegastructureGridViewComponent`) that draws their grid in editor viewports, on every placed one, not only when selected (the user's call, 2026-12-12), and a modular megastructure's construction adds preview copies of its parts' static meshes in editor worlds: transient and `RF_DuplicateTransient`, so they're never saved or copied into PIE. `FRafGridView` works out the grid's shapes for the views and the debug view.
- **Debug:** the grid view (`raf.World.DebugMegastructureGrid`) and the state test (`raf.World.TestMegastructureState`) are in `Source/Raf/World/RafWorldDebug.cpp` for now.
