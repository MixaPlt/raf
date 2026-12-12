# The research outpost

Hand-modelled modules made to the grid (`README.md`), in `Content/World/Megastructures/ResearchOutpost/`, with their sources in `SourceArt/World/ResearchOutpost_AirlockExit/` and `ResearchOutpost_Intersection/`. Both are worn by the pixel grain (`Grain` 0.5, `Grime` 0.2; `Source/Raf/Vehicles/PixelGrainWear.md`).

## The airlock exit

`BP_ResearchOutpost_AirlockExit` is the first module (the user's calls, 2026-12-05 and 06).
- **Mesh:** `SM_ResearchOutpost_AirlockExit`, painted clean by `bake_airlock.py` and worn by `M_ResearchOutpost_AirlockExit`.
- **Air:** a capsule lying along the barrel, out to the hull's outer face and 17 cm out of the connection hole.
- **Door:** its outer door, `Door` (`SM_ResearchOutpost_AirlockExit_Door`, pivot on the hinge line), starts closed. Interact on it ("open door", "close door") flips `DoorToggle`, and `DoorMover` swings it 90° outward or back on every machine. Open, the doorway is as wide as the connection hole and is the water's edge.
- **On the grid:** it fills 3 × 3 × 2 cells: three in a row for the barrel, its porch and the door's swing, with a hatch socket on the first cell's `NegX` face, and the cells on both sides and above for what stands on its hull. Its mesh, air and door sit 200 cm back and 100 cm up from the root, which puts the connection hole on that face and the floor at the root's height. The pumps reach 37 cm under its cells.

## The intersection

`BP_ResearchOutpost_Intersection` (the user's calls, 2026-12-06): a round room on 3 × 3 × 2 cells with a wall hatch on each outer face and a shaft down through the floor, hull and handrails only.
- **Mesh:** `SM_ResearchOutpost_Intersection`. Its bolts are baked into `T_ResearchOutpost_Intersection_N` (`build_intersection.py`, then `bake_intersection.py`, then the export). Each slot has an instance of `M_ResearchOutpost_Intersection` (colour, metallic, roughness). It collides as `SM_ResearchOutpost_Intersection_Collision`.
- **On the grid:** its origin is the middle cell, with a hatch socket on the middle of each side and a shaft socket down from the origin cell, its Side `PosY`.
- **Air:** boxes. Four turned 45° apart fill the round room up to the top of the wall, two more the ceiling's dome, one along each pair of hatches reaches 5 cm out of them, and one reaches 5 cm out of the shaft.
