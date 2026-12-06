# Megastructure grid (design)

A design for the grid that modular megastructures' modules stand on, and for how a module describes its connection points. All of Building it is built. It extends `ARafModularMegastructure` and `ARafMegastructureModule` (README, Megastructures), whose **Layout** was a list of free transforms. Generation, which will read this data, is out of scope for now (the user's call, 2026-12-05). Generated structures are megastructures, not "buildings": players will build by hand later, and that name is theirs (the user's call, 2026-12-05).

The user's answers are under Decided. Sources are listed at the end.

## Grid

- **Cell:** a 4 × 4 × 4 m cube (400 uu), the same size as the terrain's cells, though not aligned to them (the user's call, 2026-12-05). Floor to floor is 4 m.
- **Coordinates:** integer `FIntVector` cells in the megastructure's own space. Cell (0,0,0) is centered on the megastructure's origin in X and Y, with its floor, the surface players walk on, at Z = 0. A cell's floor center is `Cell * 400`, and the cell reaches from 100 cm under its floor to 300 cm over it, which puts a wall hatch's center on the center of the cell's face, so the airlock's barrel, 3.9 m across around its hatch, fits a cell (the user's call, 2026-12-06).
- **Turns:** quarter turns of yaw only, 0 to 3, as megastructures already stand. Nothing tilts, so up stays up and the cells stay boxes aligned with the megastructure.
- **Faces:** a cell has six, `ERafGridFace`: `PosX`, `NegX`, `PosY`, `NegY`, `Up`, `Down`. A quarter turn maps `PosX → PosY → NegX → NegY → PosX` and leaves `Up` and `Down` alone. Turning a cell offset is `(X, Y) → (−Y, X)`, integers only.
- **Integers only:** footprints, sockets and placements are cells, faces and turns, never floats, so adjacency checks are exact. Only the server holds the layout; modules replicate their transforms as now. A transform is made from them only when a module is spawned: `Location = Cell * 400`, `Yaw = Turns * 90`.

## Modules on the grid

Each module class (a Blueprint based on `ARafMegastructureModule`) describes how it sits on the grid in its class defaults, so anything can read it from the class default object without spawning the module:

- **Footprint:** `TArray<FIntVector>`, the cells it occupies, relative to its origin cell (0,0,0), which must be one of them. A module can span several cells (a 1 × 3 corridor, a 3 × 3 × 2 hall), as Tessera's big tiles are integer offsets from an origin cell.
- **Pivot:** the Blueprint's root is the origin cell's floor center, as in Skyrim's kits. Pick it once: moving a pivot later means fixing every placement.
- **Hull inside the footprint:** a module keeps its walls, floor and ceiling inside its own cells and stops at the cell faces. Neighbours then never overlap, and each module keeps its own air volume and pressure hull, which the user asked for. At a socket the hull comes out to the cell face, in a flat ring 20 cm wide around the hole, so any two hulls meet there without a gap. The cost is a double wall where two modules touch, which suits pressure hulls. This is Skyrim's kit rule; Fortnite's kit instead centers its walls on the grid line so neighbours share one, which doesn't give each module its own hull.
- **Connection points:** `TArray<FRafMegastructureSocket>`, below.

## Connection points

A connection point, a socket, is an opening in the module's hull on one face of one of its cells:

```cpp
USTRUCT(BlueprintType)
struct FRafMegastructureSocket
{
    FIntVector Cell;                                // in the footprint, relative to the origin cell
    ERafGridFace Face;                              // which face of that cell the opening is on
    TObjectPtr<URafMegastructureSocketType> Type;   // what kind of opening
    ERafGridFace Side;                              // for a type with a side: the wall face its ladder stands toward
};
```

- **Types are assets.** `URafMegastructureSocketType` is a small data asset, one per kind of opening, in `Content/World/Megastructures/Sockets/`: `DA_Socket_Hatch` (in walls: round, 2 m across, walked through) and `DA_Socket_Shaft` (in floors and ceilings: round, 1 m across, climbed through on a ladder, `Source/Raf/Climbing`), with more kinds later: doors first, then vehicle docks (the user's calls; docks are left out of this first stage, 2026-12-06). Each kind has its own opening, so a new kind is a new asset and modules modelled to it, with no code. Assets, not names (the user's call, 2026-12-06): a reference can't be misspelled, and the asset holds what code reads of a type: which faces it may be on and whether it has a side. The opening itself is modelled:
  - **Opening:** the hole's shape, size and place on the face (the user's calls, 2026-12-06):

    | Type | Faces | Opening | Side |
    |---|---|---|---|
    | Hatch | `PosX`, `NegX`, `PosY`, `NegY` | round, 2 m across, centered across the face, its bottom level with the floor, as the current airlock's connection hole | no |
    | Shaft | `Up`, `Down` | round, 1 m across, centered on the face | yes: where its ladder stands |

    Every socket of one type has exactly this hole, so any two modules with matching sockets meet without gaps, and their air volumes reach through the hole and overlap (`Source/Raf/Water/README.md`): each module's air reaches a little past the cell face at each socket, as the airlock's reaches 17 cm out of its hole, so neighbours' air never just meets on the face. Modules are modelled to it in Blender.
  - **Has a side:** whether its sockets name one (Shafts have a side, below).
- **Shafts have a side.** The hole is round, but its ladder isn't: it stands at one edge, and climbers hang on its other side and step off past it at the top (`Source/Raf/Climbing/README.md`). Two modules can be turned differently, so each shaft socket names the edge the ladder stands at, and the two must agree (the user's call, 2026-12-06):
  - **`Side`** is one of the four wall faces. It turns with the module, as faces do.
  - **The module below,** with the `Up` socket, has the ladder: at the hole's `Side` edge, 45 cm from the hole's center, from its floor to the cell's top. Its Raf Ladder's X points away from `Side`, and its **Height** is 400, the floor above. A climber hangs its capsule's radius plus 3 cm off the ladder. `BP_ThirdPersonCharacter`'s capsule is 70 cm across, so it climbs 7 cm off the hole's center, 8 cm clear of the rim on the ladder's side, and gets through (tested 2026-12-06); the C++ default, 84 cm, would climb centered with 8 cm each side. The ladder's prompt reaches two capsule widths, 140 cm, so players must be able to stand that close to it.
  - **The module above,** with the `Down` socket, has the landing and no ladder: its floor stays clear from the hole out to 1.1 m from the hole's center on the `Side` side, where climbers step off.
- **Authoring.** The sockets are an array on the module's class defaults, edited in the Blueprint's Details. To see them, `raf.World.DebugMegastructureGrid 1` draws cells and sockets in PIE, with a line to a shaft's side: green where connected, red where not. Drawing them in the Blueprint editor's viewport can come later, if the first modules need it. A check when the Blueprint compiles or saves (`IsDataValid`) reports a footprint without (0,0,0) or with a cell twice, a socket on a cell outside the footprint, a socket on a face shared by two of the module's own cells, two sockets on the same face, a socket on a face its type doesn't allow, a shaft whose Side isn't a wall face, and a missing Type.

## Connecting

Two modules' sockets connect when they're on the same face between two neighbouring cells, facing opposite ways (`PosX` against `NegX`, `Up` against `Down`), with the same type and, for shafts, the same side once each is turned with its module. Concretely, module A's socket at world cell `C` and face `F` connects to module B's socket at `C + Offset(F)` and face `Opposite(F)`, when `A.Type == B.Type` and `Turn(A.Side, A.Turns) == Turn(B.Side, B.Turns)`.

Only the same type connects, as in Dungeon Architect: two types have two different holes, which wouldn't meet without a gap.

Every other face where two modules touch is a wall. A socket that faces a wall, another type, a shaft with another side, or nothing at all is unconnected and stays an open hole: nothing seals it yet (the user's call, 2026-12-06). Like the airlock's open doorway, it's the water's edge.

## Placing modules on the grid

`FRafMegastructureModulePlacement` changes from a free `FTransform` to grid terms:

| Field | Was | Becomes |
|---|---|---|
| Where | `FTransform Transform` | `FIntVector Cell`: where the module's origin cell goes |
| Turn | (in the transform) | `int32 Turns`, 0 to 3 |

The megastructure then knows which cell each module fills and which sockets meet, without floats. A hand-made layout (`BP_TestOutpost`) is checked the same way: two modules in the same cell, or no module on cell (0,0,0), where `raf.World.GoToMegastructure` lands players, is an error, a socket that meets another type, or a shaft another side, is a warning, and the debug view shows the rest.

## Building it

1. `ERafGridFace`, the turn helpers, `FRafMegastructureSocket` and `URafMegastructureSocketType`, in a new `RafMegastructureGrid.h/.cpp`.
2. Footprint and sockets on `ARafMegastructureModule`, with `IsDataValid`.
3. A greybox hatch module set made to the grid in Blender (`raf-blender` skill): a corridor, a corner, a T, a room and a shaft.
4. Grid placements on `ARafModularMegastructure`, with the layout check and `raf.World.DebugMegastructureGrid`. Every module is on cells, with no free placements (the user's call, 2026-12-06), so `BP_TestOutpost` is laid out by hand from the greybox set, which tests it.
5. Put `BP_ResearchOutpost_AirlockExit` on cells and add it to `BP_TestOutpost` (the user's calls, 2026-12-05 and 2026-12-06). Its mesh is as it was: the cell was placed around its hatch instead. It fills 3 × 3 × 2 cells (the user's call, 2026-12-06): three in a row for the barrel, its porch and the door's swing, with its hatch on the first cell's `NegX` face, and the cells on both sides and above, which hold the posts and the top on its hull. The pumps still reach 37 cm under its cells.

Files: the new `RafMegastructureGrid.h/.cpp`, `RafMegastructureModule.h/.cpp`, `RafModularMegastructure.h/.cpp`, `RafWorldDebug.cpp`, this file, `README.md`, `.claude/rules/World.md` and `Source/Raf/ConsoleCommands.md`.

## Decided (the user, 2026-12-05 and 06)

- **Cell:** 4 m cubes.
- **Scope:** the grid and connection points first; no generation yet.
- **The airlock:** on the grid, with no module off it; the cell is placed so that its hatch is at the center of a cell's face (2026-12-06).
- **Size:** megastructures about 60 m across (15 cells).
- **Mounting:** depends on the megastructure; the first is placed by hand above the surface for tests (2026-12-06).
- **Vehicles:** dock on certain modules only; docks are left out of this first stage (2026-12-06).
- **Socket types:** data assets (2026-12-06).
- **Unconnected openings:** stay open; no caps for now (2026-12-06).
- **Connection kinds:** several, with doors later (2026-12-06).
- **Hatches (2026-12-06):** wall hatches round, 2 m across, walked through; floor hatches round, 1 m across, with a ladder.
- **Shaft sides (2026-12-06):** modules can be turned differently, so the sides of two shaft sockets must match.

## Sources

What the design takes from each:

- **Kits on a grid** (Joel Burgess, "Skyrim's Modular Approach to Level Design", GDC 2013): footprints are multiples of one size, or gaps and overlaps creep in; pivot at the floor's center; walls inside the footprint. https://gamedeveloper.com/design/skyrim-s-modular-approach-to-level-design
- **Walls on the boundary instead** (Fortnite / UEFN: 5.12 m tiles, 3.84 m walls, 24 cm thick, centered on the cell's edge). Rejected here: a shared wall needs an owner per face, and our modules each keep their own air and hull. https://dev.epicgames.com/documentation/fortnite/architectural-modeling-guidelines-in-unreal-editor-for-fortnite?lang=en-US
- **Other grids:** Bethesda's floor tiles are about 3.7 m, Space Engineers' large blocks 2.5 m, Satisfactory's world grid 8 m. No source names 4 m as a standard; it fits Unreal's 100 cm grid and the terrain's cells. https://satisfactory.wiki.gg/wiki/World_grid, https://spaceengineers.wiki.gg/wiki/Blocks
- **Typed connections** (Dungeon Architect's snap builder: doors join only with the same Connection asset; Edgar: doors match by length or by socket, unused ones get door blockers). https://coderespawn.github.io/dungeon-architect-snap-map-user-guide-ue4, https://ondrejnepozitek.github.io/Edgar-Unity/docs/3d/basics/room-templates
- **Faces typed by profile** (Marian Kleineberg's infinite WFC city: each of a block's six faces carries a profile that decides its neighbours). https://marian42.de/article/infinite-wfc/
- **Vertical connectors with a turn** (Kleineberg's first WFC city: a vertical connector has a rotation index, 0 to 3, that must match its neighbour's, or is flagged rotationally invariant). The shaft's Side is that index. https://marian42.de/article/wfc/
- **Multi-cell modules** as integer cell offsets from an origin cell (Tessera's big tiles). https://boristhebrave.com/docs/tessera/6/articles/tutorials/big_tiles.html
