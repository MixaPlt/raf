# The laboratory

Hand-modelled parts in the laboratory's style. So far it has one insert, made to the grid (`README.md`), one prop and no modules.

| Asset | In `Content/World/` | What it is |
|---|---|---|
| `BP_Laboratory_SmallDoor` | `Laboratory_SmallDoor/` | The small sliding door, an insert for square openings. |
| `SM_Laboratory_SmallDoor_Frame`, `_Leaf`, `_Surround` | `Laboratory_SmallDoor/` | Its meshes. |
| `SM_Laboratory_Keylock` | `Laboratory_Keylock/` | The keylock, a wall-mounted keypad with a card reader. It has no Blueprint yet. |

## The small door

`BP_Laboratory_SmallDoor` (`Content/World/Laboratory_SmallDoor/`, source in `SourceArt/World/Laboratory_SmallDoor/`) is a sliding door for a square opening (the user's calls, 2026-12-12).
- **Meshes:** the frame (`SM_Laboratory_SmallDoor_Frame`, 152 × 213 cm, with a way through 108 cm wide and 200 cm high), the leaf (`_Leaf`) and the surround (`_Surround`), a wall panel that fills the rest of the 2.4 × 2.4 m opening. All three are 20 cm deep or less, centered on the face, with their pivots on the floor, so they sit 100 cm under the root. They are low-poly shells baked by `bake_laboratory_small_door.py`, each with its own textures on an instance of `M_Laboratory_SmallDoor`; the porthole's glass is the research sub's.
- **Door:** it starts closed. Interact on any of the three ("open door", "close door") flips `DoorToggle`, and `DoorMover` slides the leaf 108 cm away from its handle, through the surround into the wall, on every machine. It stays open until someone closes it.
- **Collision:** boxes for the pillars, the lintel, the surround and the leaf. The threshold, 1.5 cm high, has none.

## The keylock

`SM_Laboratory_Keylock` (`Content/World/Laboratory_Keylock/`, source in `SourceArt/World/Laboratory_Keylock/`) is a wall-mounted keypad for laboratory doors: a screen, a 3 × 3 keypad and a card reader. It's a mesh only: no Blueprint uses it, and it opens nothing yet.
- **Mesh:** a low-poly shell baked by `bake_laboratory_keylock.py`, with its front along X and its pivot at the center of its back, which lies on the wall.
- **Materials:** `M_Laboratory_Keylock` with **Glow** and **Tint**, through two instances: `MI_Laboratory_Keylock_Body` on the `Body` slot, and `MI_Laboratory_Keylock_ReaderLight` on the `ReaderLight` slot, the card reader's tap pad, so its light can change apart from the body's.
