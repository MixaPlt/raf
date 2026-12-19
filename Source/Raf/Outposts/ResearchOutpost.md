# The research outpost

Hand-modelled modules, doors and a panel made to the grid (`README.md`), a cryochamber, and the dining hall's and the cryo lab's furniture. The five modules' Blueprints are in `Content/Outposts/ResearchOutpost/`, with each model's meshes and textures beside them in a folder named after it (`AirlockExit/`, `Intersection/`, `DiningHall/`, `CryoLab/`, `ToiletRoom/`), their sources in `SourceArt/World/ResearchOutpost_<Model>/`, and all but the cryo lab and the toilet room are worn by the pixel grain (`Grain` 0.5, `Grime` 0.2; `Source/Raf/Vehicles/PixelGrainWear.md`).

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

## The dining hall

`BP_ResearchOutpost_DiningHall` (the user's calls, 2026-12-14): an octagonal room on 3 × 3 × 2 cells, 9.1 m across inside, with a square socket for the small door, four wall windows and two in the vault, and a level skylight of beams. Seen from inside, the kitchen wall is right of the door, a booth stands at each window, and the two walls opposite are blank.
- **Meshes:** `SM_ResearchOutpost_DiningHall` (24.3k triangles, not Nanite: the user's call) and `_Glass`, built by `build_dining_hall.py` (`SourceArt/World/ResearchOutpost_DiningHall/`). The hull holds the walls, vault, skylight, lamps and vents, and fillers round the booths, which hide the space behind them, so the booths must stand where it puts them. Each slot has an instance of `M_ResearchOutpost_Intersection` with a flat normal map; the lamps are an instance of `M_Sub_Screen` and the glass of `M_Sub_Glass`. It collides as `SM_ResearchOutpost_DiningHall_Collision`, glass included.
- **Furniture:** four booths (`BoothCouch/`) with their tables (`DiningTable/`), the kitchen unit (`KitchenUnit/`) with two coffee machines (`CoffeeMachine/`) on its counter, and two bins (`Bin/`) beside the booths nearest the kitchen and the door: components of the module, each its own model beside the Blueprint.
- **On the grid:** its origin is the middle cell, with the square socket on the middle of the `PosX` side. The room's axis stands 90 cm toward the socket from the root, so the door wall meets the face in a 30 cm collar.
- **Air:** four boxes turned 45° apart fill the octagon out to the walls' outer face up to the vault, four more each fill the vault's lower part and the skylight's opening, and one reaches 5 cm out of the socket.

## The cryo lab

The start room, where players wake in cryochambers (the user's calls, 2026-12-16): a white lab on 3 × 4 × 2 cells, 11.4 m wide, 15.6 m long and 6.2 m high inside, flat outside on the cells' faces. The end walls, with the sockets, are 20 cm thick, and the rest 30 cm. Its Blueprint is `BP_ResearchOutpost_CryoLab`, with its meshes in `CryoLab/`. The test outpost has one (`Greybox.md`).
- **Meshes:** `SM_ResearchOutpost_CryoLab` (10.8k triangles, not Nanite) and `_Glass`, built by `build_cryo_lab.py` (`SourceArt/World/ResearchOutpost_CryoLab/`). The walls, floor and ceiling are flat panels on `Panel_White` with the shared panel material's `MI_OutpostPanel_White` (`Content/Outposts/Panel/`). The other slots have the lab's own instances: `M_ResearchOutpost_Intersection`'s, with Paint and Interior in the panels' white, and copies of the dining hall's lamp and glass. It collides as `SM_ResearchOutpost_CryoLab_Collision`, glass included.
- **Vents:** the vent panel's three sizes (`SourceArt/World/ResearchOutpost_VentPanel/`) are merged into the hull when it's built, so rebuild, export and reimport the hull after the vent panel changes.
- **Import:** Interchange with Blender's normals, full-precision UVs (the panels' positions are in cm) and no lightmap UVs.
- **On the grid:** its origin is cell (0,0,0) of cells −1..2 along X, −1..1 along Y and 0..1 up, the room's middle 2 m along X. Square sockets for the double door are on the end walls' outer cells: `NegX` of (−1, ±1, 0) and `PosX` of (2, ±1, 0). Each door stands centred between a pilaster and the rib in the corner.
- **Air:** one box fills the room out to the walls' outer faces up to halfway up the ceiling's 45° corners, a narrower one the band between them, and one reaches 5 cm out of each socket.
- **Inside:** a portal rib across the middle makes two bays, each 7.05 m clear along the long walls in front of the 30 cm skirting. The cryochambers stand along the −Y wall, and a glass window fills each bay of the +Y wall (the Blueprint's directions: `build_cryo_lab.py`'s Y is the other way). The central machine goes between the end walls' pilasters, 4.7 m apart. Each bay has two strip lights on each side of the ceiling, toward the bay's middle (the user's call, 2026-12-17).
- **Furniture** (the user's calls, 2026-12-17, after the furnished concept): components of the module.
  - Four cryochambers (`BP_ResearchOutpost_Cryochamber`, as child actors) in a row from the −X end wall, 10 cm apart, backs 20 cm off the −Y wall's skirting. The first stands 73 cm from the end wall, half across that end's −Y door. At 1.92 m wide the four no longer fit in the −X bay, so the fourth stands in front of the middle rib, which fits behind it: the user chose this over two each side of the rib, both times (2026-12-17, 2026-12-18).
  - Two rows of two desks (`Desk/`) end to end in the −X bay, toward the windows, their sitters facing +X, with a drawer unit (`Desk/`) under each by the join and a chair (`Chair/`) at each, turned up to 20° (the user placed them, 2026-12-17). The desks, drawer units and chairs are 15% over real size, since at real size they looked small beside the character: the desk tops are 86 cm high, the seats 55 cm.
  - A computer set on each desk, children of its desk component (`Desk<n>_Monitor1`–`3`, `_Keyboard`, `_Computer`), as in the concept: three monitors (`Monitor/`) side by side, the outer two turned 25° inward, a keyboard (`Keyboard/`) in front, and a tower (`Computer/`) on the floor under the desk's other end from its drawer unit. 15% over real size like the desk; one static mesh each, their sources in `SourceArt/World/ResearchOutpost_<Model>/`. They take the desk's and chair's material instances; the monitor's screen is off, on its own slot (`MI_ResearchOutpost_Monitor_Screen`).
  - The towers can be grabbed (the user's call, 2026-12-18): each `Desk<n>_Computer` is a Child Actor of `BP_ResearchOutpost_Computer`, a physics prop (`Source/Raf/Grabbing`) with the tower's mesh, 12 kg and the prompt "grab computer". Like the cryochambers, they don't show in an outpost's editor preview.
  - The supercomputer (see below) at the +X end, between the end wall's pilasters: `Supercomputer` with `Supercomputer_Glass` under it, at (760, 0, 0) cm, turned 180° to face the room. That leaves 1.1 m clear behind its base plate and 74 cm beside it to each pilaster.

## The toilet room

`BP_ResearchOutpost_ToiletRoom`, behind the cryo lab's right door (the user's calls, 2026-12-18, after their concept in `References/`): 7.6 × 7.6 m and 2.8 m high inside, flat outside on the cells' faces, with no text anywhere. Seen from the door: two stalls on the left with an open urinal alcove beyond them, the sinks' wall on the right, and a round window in the far wall.
- **Meshes:** `SM_ResearchOutpost_ToiletRoom` (5.8k triangles, not Nanite) and `_Glass`, built by `build_toilet_room.py` (`SourceArt/World/ResearchOutpost_ToiletRoom/`). The walls, floor, ceiling and stalls are flat panels on `Panel_Grey` with `MI_OutpostPanel_Grey`; the other slots have copies of the cryo lab's instances, Paint and Interior in the panels' grey, and a yellow for the floor lines. It collides as `SM_ResearchOutpost_ToiletRoom_Collision`, glass included; pipes, lamps, vents, grab bars and floor lines don't collide. Imported like the cryo lab's, and its vents come from the vent panel the same way.
- **On the grid:** its origin is the door's cell, the room's cells (0,0,0), (1,0,0), (0,-1,0) and (1,-1,0), and its Square socket the origin cell's `NegX` face, in the right part of the near wall.
- **Air:** one box fills the room out to the cells' faces from the floor to the ceiling, and one reaches 5 cm out of the socket.
- **Stalls:** 2.0 m wide and 1.8 m deep inside, behind a 20 cm front wall up to the ceiling, with a 6 cm slot in its middle. Their sliding doors are a model of their own: way through 0.90 × 2.20 m, a leaf 0.96 × 2.24 m and 4 cm thick that slides 0.92 m toward the far wall into the slot, clear of everything by 1 cm.
- **Fittings,** each a model of its own, 15% over real size: a toilet in each stall beside its grab bar, two urinals and a divider in the alcove, a 3 m sink counter with mirrors along the right wall, cabinets, tanks and gas bottles along the far wall left of the window, and a bin by the counter. `build_toilet_room.py`'s `Preview_Fittings` holds their places.

## The small door

`BP_Laboratory_SmallDoor` (`Content/Outposts/ResearchOutpost/`, its meshes in `SmallDoor/`, source in `SourceArt/World/Laboratory_SmallDoor/`) is an insert: a sliding door for a square opening (the user's calls, 2026-12-12). The laboratory in its name is the research outpost.
- **Meshes:** the frame (`SM_Laboratory_SmallDoor_Frame`, 152 × 213 cm, with a way through 108 cm wide and 200 cm high), the leaf (`_Leaf`) and the surround (`_Surround`), a wall panel that fills the rest of the 2.4 × 2.4 m opening. All three are 20 cm deep or less, centered on the face, with their pivots on the floor, so they sit 100 cm under the root. They are low-poly shells baked by `bake_laboratory_small_door.py`, each with its own textures on an instance of `M_Laboratory_SmallDoor`; the porthole's glass is the research sub's.
- **Door:** it starts closed. Interact on any of the three ("open door", "close door") flips `DoorToggle`, and `DoorMover` slides the leaf 108 cm away from its handle, through the surround into the wall, on every machine. It stays open until someone closes it.
- **Collision:** boxes for the pillars, the lintel, the surround and the leaf. The threshold, 1.5 cm high, has none.

## The double door

`BP_ResearchOutpost_DoubleDoor` (its meshes in `DoubleDoor/`, source in `SourceArt/World/ResearchOutpost_DoubleDoor/`) is an insert: two leaves that slide apart in a square opening, after the doors in the cryo lab's concept (the user's calls, 2026-12-18).
- **Meshes:** the frame (`SM_ResearchOutpost_DoubleDoor_Frame`, 2.0 × 2.4 m, with a way through 1.40 m wide and 2.25 m high and a lamp in its head), the leaves (`_LeafLeft`, `_LeafRight`) and the surround (`_Surround`), which fills the rest of the 2.4 × 2.4 m opening level with both 20 cm walls' faces. The frame stands 8 cm out of each wall into the room. 5.6k triangles in all, built by `build_double_door.py`, on flat colours: instances of `M_FlatCol`, Paint in the walls' white, and of `M_Sub_Screen` for the lamp. Their pivots are on the floor, centred on the face, so they sit 100 cm under the root.
- **Door:** it starts closed. Interact on it ("open door", "close door") flips `DoorToggle`, and `DoorMover` slides each leaf 76 cm along its outer side, into the walls beside the opening, on every machine.
- **Collision:** boxes for the jambs, the head and the surround's sides, and two hulls for each leaf. The threshold, 1.5 cm high, has none.

## The square panel

`BP_ResearchOutpost_SquarePanel` (its mesh in `SquarePanel/`, source in `SourceArt/World/ResearchOutpost_SquarePanel/`) is an insert that closes a square opening leading nowhere as plain wall (the user's call, 2026-12-18): a plug of the named cell's 20 cm wall, flush with both its faces, so name it from the module's cell.
- **Mesh:** `SM_ResearchOutpost_SquarePanel`, 14 triangles, built by `build_square_panel.py`. Inside, two panels in the cryo lab's wall rows and its kick strip, 4 cm out into the room; outside, flat paint. Its slots take the cryo lab's instances (`MI_OutpostPanel_White` and the lab's Paint and Metal), so it matches the cryo lab's end walls. Imported like the cryo lab's hull.
- **Collision:** one box, the plug.

## The cryochamber

`SM_ResearchOutpost_Cryochamber_Nanite`, with `_Nanite_Glass` and `_Nanite_Lid` (`Content/Outposts/ResearchOutpost/Cryochamber/`, source in `SourceArt/World/ResearchOutpost_Cryochamber/`): a walk-in chamber 2.75 m tall, 1.92 m wide and 1.71 m deep behind a glass lid (the user's calls, 2026-12-13; 20% over its first size since 2026-12-18).
- **Blueprint:** `BP_ResearchOutpost_Cryochamber`, beside the modules' (the user's call, 2026-12-17): `Body`, `Glass` and `Lid` under a Static `Root`, all Static and `BlockAll`. It doesn't replicate: every machine spawns its own copies from the cryo lab's child actor components.
- **Meshes:** the Nanite version is the one to use (the user's call, 2026-12-14: the baked one's shadows looked coarse). The body is the high-poly that `build_cryochamber.py` builds, 333k triangles with Nanite on, one flat material per part: instances of `M_FlatCol`, and of the research sub's `M_Sub_Screen` for the parts that glow. Nanite draws no translucency, so the canister's glass is its own regular mesh, and the lid (2.4k triangles, with its window) is one too. `nanite_cryochamber.py` in the `.blend` splits them, scales them by its `SCALE` (1.2) and exports them; `build_cryochamber.py` builds at the first size. The lid's window and the canister's glass use `MI_ResearchOutpost_Cryochamber_Glass`, the research sub's glass.
- **Baked version:** deleted from Content (the user's call, 2026-12-14). `bake_cryochamber.py` and the low mode of `build_cryochamber.py` stay in the `.blend`, with their last export beside it, if a baked version is ever needed again.
- **Lid:** its own mesh, with its pivot on the hinge line at its +Y edge, where it swings out: (56.4, 42.7, 0) cm in the Blueprint. Nothing opens it yet.
- **Collision:** hulls round the floor, walls, roof, header and canister leave the room behind the lid free (94 cm wide, 2.2 m high); the lid's is a box.

## The supercomputer

`SM_ResearchOutpost_Supercomputer` and `_Glass` (`Content/Outposts/ResearchOutpost/Supercomputer/`, source in `SourceArt/World/ResearchOutpost_Supercomputer/`): the cryo lab's central machine, after the user's turnaround sheet (`References/`). Nothing moves (the user's call, 2026-12-17).
- **Size:** 5.6 m tall, 3.2 m wide and 2.7 m deep over its base plate, 60 cm under the lab's ceiling. `build_supercomputer.py` builds the machine at the sheet's size and scales it by 1.16. The console, which players use, is built at the furniture's 15%-over-real size: its keypad is 1.06–1.20 m high, its screens 1.3–1.9 m.
- **Meshes:** like the cryochamber's: the body is high-poly (70k triangles) with Nanite on, one flat material per part, and the glass of the pipes and canisters is its own regular mesh. Imported through Interchange with Blender's normals and no lightmap UVs.
- **Materials:** the model's own instances: `M_FlatCol` for its colours, and `M_Sub_Screen` for `Glow` (the fluid inside the glass) and `Light` (the racks' lights). The console's screens are off (the user's call): dark glass on their own slot, `MI_ResearchOutpost_Supercomputer_Screen`, for a lit material to replace later. The glass is the research sub's (`MI_ResearchOutpost_Supercomputer_Glass`).
- **Collision:** hulls round the base plate (low enough to step onto), the column, the cap, the console's body and keypad desk, the pipes in front, and each tank with its canister. The glass has none: the body's hulls cover it.
