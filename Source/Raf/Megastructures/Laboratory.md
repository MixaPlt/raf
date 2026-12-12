# The laboratory

Hand-modelled modules and parts in the laboratory's style: every custom module, all but the greybox set, belongs to it (the user's call, 2026-12-12). Modules and inserts are made to the grid (`README.md`). The two modules were made as the research outpost and keep that name in their assets and folders.

| Asset | In `Content/World/` | What it is |
|---|---|---|
| `BP_ResearchOutpost_AirlockExit` | `Megastructures/ResearchOutpost/` | The airlock exit, a module with an outer door. |
| `BP_ResearchOutpost_Intersection` | `Megastructures/ResearchOutpost/` | The intersection, a round room with four hatches and a shaft. |
| `SM_ResearchOutpost_AirlockExit`, `_AirlockExit_Door`, `_AirlockExit_Collision`, `SM_ResearchOutpost_Intersection`, `_Intersection_Collision` | `Megastructures/ResearchOutpost/` | Their meshes. |
| `BP_Laboratory_SmallDoor` | `Laboratory_SmallDoor/` | The small sliding door, an insert for square openings. |
| `SM_Laboratory_SmallDoor_Frame`, `_Leaf`, `_Surround` | `Laboratory_SmallDoor/` | Its meshes. |
| `SM_Laboratory_Keylock` | `Laboratory_Keylock/` | The keylock, a wall-mounted keypad with a card reader. It has no Blueprint yet. |

The modules' sources are in `SourceArt/World/ResearchOutpost_AirlockExit/` and `ResearchOutpost_Intersection/`. Both modules are worn by the pixel grain (`Grain` 0.5, `Grime` 0.2; `Source/Raf/Vehicles/PixelGrainWear.md`).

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

## The small door

`BP_Laboratory_SmallDoor` (`Content/World/Laboratory_SmallDoor/`, source in `SourceArt/World/Laboratory_SmallDoor/`) is a sliding door for a square opening (the user's calls, 2026-12-12).
- **Meshes:** the frame (`SM_Laboratory_SmallDoor_Frame`, 152 × 213 cm, with a way through 108 cm wide and 200 cm high), the leaf (`_Leaf`) and the surround (`_Surround`), a wall panel that fills the rest of the 2.4 × 2.4 m opening. All three are 20 cm deep or less, centered on the face, with their pivots on the floor, so they sit 100 cm under the root. They are low-poly shells baked by `bake_laboratory_small_door.py`, each with its own textures on an instance of `M_Laboratory_SmallDoor`; the porthole's glass is the research sub's.
- **Door:** it starts closed. Interact on any of the three ("open door", "close door") flips `DoorToggle`, and `DoorMover` slides the leaf 108 cm away from its handle, through the surround into the wall, on every machine. It stays open until someone closes it.
- **Collision:** boxes for the pillars, the lintel, the surround and the leaf. The threshold, 1.5 cm high, has none.

## The keylock

`SM_Laboratory_Keylock` (`Content/World/Laboratory_Keylock/`, source in `SourceArt/World/Laboratory_Keylock/`) is a wall-mounted keypad for laboratory doors: a screen, a 3 × 3 keypad and a card reader. It's a mesh only: no Blueprint uses it, and it opens nothing yet.
- **Mesh:** a low-poly shell baked by `bake_laboratory_keylock.py`, with its front along X and its pivot at the center of its back, which lies on the wall.
- **Materials:** `M_Laboratory_Keylock` with **Glow** and **Tint**, through two instances: `MI_Laboratory_Keylock_Body` on the `Body` slot, and `MI_Laboratory_Keylock_ReaderLight` on the `ReaderLight` slot, the card reader's tap pad, so its light can change apart from the body's.
