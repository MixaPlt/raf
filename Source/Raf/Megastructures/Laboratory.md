# The laboratory

Hand-modelled parts in the laboratory's style, made to the grid (`README.md`). So far it has one insert and no modules.

## The small door

`BP_Laboratory_SmallDoor` (`Content/World/Laboratory_SmallDoor/`, source in `SourceArt/World/Laboratory_SmallDoor/`) is a sliding door for a square opening (the user's calls, 2026-12-12).
- **Meshes:** the frame (`SM_Laboratory_SmallDoor_Frame`, 152 × 213 cm, with a way through 108 cm wide and 200 cm high), the leaf (`_Leaf`) and the surround (`_Surround`), a wall panel that fills the rest of the 2.4 × 2.4 m opening. All three are 20 cm deep or less, centered on the face, with their pivots on the floor, so they sit 100 cm under the root. They are low-poly shells baked by `bake_laboratory_small_door.py`, each with its own textures on an instance of `M_Laboratory_SmallDoor`; the porthole's glass is the research sub's.
- **Door:** it starts closed. Interact on any of the three ("open door", "close door") flips `DoorToggle`, and `DoorMover` slides the leaf 108 cm away from its handle, through the surround into the wall, on every machine. It stays open until someone closes it.
- **Collision:** boxes for the pillars, the lintel, the surround and the leaf. The threshold, 1.5 cm high, has none.
