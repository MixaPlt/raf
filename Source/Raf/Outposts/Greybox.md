# The greybox set

Plain modules and inserts made to the grid (`README.md`), for laying out test outposts, and the test outpost laid out from them.

## Modules

In `Content/Outposts/Greybox/`, with a 1 m floor and 20 cm ceiling and walls:
- `BP_Greybox_Corridor`, `BP_Greybox_Corner` and `BP_Greybox_Tee`: one cell, with two or three wall hatches.
- `BP_Greybox_Room`: 2 × 2 cells, with four hatches.
- `BP_Greybox_Shaft`: one cell, with a hatch and a shaft through its floor and its ceiling.
- `BP_Greybox_SquareCorridor`: one cell, with a square opening at each end.

`build_greybox_modules.py` in `SourceArt/World/Greybox_Modules/SM_Greybox_Modules.blend` builds the meshes from its `MODULES` table of cells and openings, which each Blueprint's Footprint and Sockets repeat: change both. The meshes collide as drawn (Use Complex Collision As Simple). Each module's air is one box out to its cell faces, from the floor's top to the ceiling's underside, plus a box reaching 5 cm out of each opening.

The shaft's ladder, `SM_Greybox_Ladder`, has no collision and stands on the hatch's side of the hole with its back to the hatch, so players coming in reach it. `LadderVolume` and `LadderClimb` (**Height** 400, the floor above) are set up as `BP_ResearchSub`'s.

## Inserts

Beside the modules, made by `build_greybox_inserts.py` in `SourceArt/World/Greybox_Inserts/SM_Greybox_Inserts.blend`, colliding as drawn:
- `BP_Greybox_SquareDoor` (the user's calls, 2026-12-07): fixed side panels, `Frame`, 20 cm wide inside the opening and through both collars, leaving 2 m between them, and two leaves, `LeafA` and `LeafB` (the second turned half around), 6 cm thick, that meet in the middle. Two leaves, since one 2 m leaf would slide past the cell's edge. Any player opens and closes it with Interact on `DoorToggle` ("open door", "close door"), and `DoorMover` slides the leaves 90 cm into the walls on every machine, stopping with their edges 10 cm out of the side panels. It starts closed.
- `BP_Greybox_SquarePanel` closes the opening.
- `BP_Greybox_SquareToHatch` is an adapter (Type Square, Other Type Hatch): a plate in the square side's collar with the round hatch's hole. The hatch and its ring are 2.4 m across and sit on the floor, so they fit inside the square. It has no door: the round side has no solid wall for leaves.

## The test outpost

`BP_TestOutpost` (`Content/Outposts/`) is laid out by hand from the greybox set and the research outpost (`ResearchOutpost.md`):
- the room on cell (0,0,0), where `raf.World.GoToOutpost` puts players
- off one side, a corridor, a T with a corner off it, and two stacked shafts with a corridor and a corner upstairs
- on the room's other side, the airlock exit on cell (-1,0,0), turned around
- off the room's `NegY` hatch, the intersection on cell (1,-2,0)
- off the room's `PosY` hatch, two square corridors on cells (0,2,0) and (0,3,0), turned once: the adapter joins the hatch to the first, the research outpost's small door joins the first to the second (the user's call, 2026-12-12; `BP_Greybox_SquareDoor` stands nowhere now)
- past the second square corridor, the dining hall on cell (0,5,0), turned three times, behind another small door (the user's call, 2026-12-14; `BP_Greybox_SquarePanel` stands nowhere now)
- off the intersection's `NegY` hatch, two square corridors on cells (1,-4,0) and (1,-5,0), turned once, the first joined by the adapter, and past them the cryo lab on cell (0,-8,0), turned once, behind the research outpost's double door (the user's calls, 2026-12-17 and 18; the second corridor since 2026-12-19, which makes room for the toilet room), with a square panel in each of the two openings in its far end wall (2026-12-18)
- beside the cryo lab's entrance, behind another double door, the toilet room on cell (-1,-5,0), turned once (the user's call, 2026-12-19)

Seven hatches and shafts lead nowhere. One `BP_TestOutpost` stands in `Lvl_WorldGenTest` by hand (the user's call, 2026-12-06), about 10 m above the vehicles, turned around, with its airlock exit toward them, inside a Nav Mesh Bounds Volume for creatures (`Source/Raf/Creatures`).
