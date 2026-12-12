# Water

Where water is, and where air is. Air is declared: each submarine segment and each room of a structure carries an air volume. In a level with a world generator, everything outside them is water. Any system can ask whether a point is in water and which air volume it's in. Swimming asks first: players swim in water and walk where there's air.

## The user's calls

- **No sea surface:** players can't reach it (2026-11-18).
- **Air volumes are submarine segments,** of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside (2026-11-18).
- **Air volumes are for more than swimming:** other features will use them (2026-11-24).
- **Flooding** (segments that fill with water, so players inside must swim) comes later, and must fit without redoing this (2026-11-24).
- **Openings:** there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends (2026-11-24).
- **Steering:** swimmers go where the camera looks (2026-11-18). Jump and Crouch move them up and down (2026-11-24).
- **Buoyancy:** idle swimmers hang still (2026-11-18).
- **Stopping:** a swimmer who lets go stops within about a meter (2026-11-24).
- **Outside a moving submarine:** nothing for now (2026-11-18).
- **Drops** behave in water as in air for now (2026-11-24).
- **`IsInWater`** answers only yes or no. A feature that needs more gets a function of its own (2026-11-24).
- **Swim clips** are Mixamo's Treading Water and Swimming (2026-11-25).
- **Swimmers tilt toward the swim direction:** flat swimming forward, pitched up or down with the movement, upright when hovering (2026-11-25).

## Files

| File | What it is |
|---|---|
| `RafAirVolumeComponent` | `URafAirVolumeComponent` (Raf Air Volume), the `RafObjectChannel_AirVolume` constant and the preset's name. |
| `RafWaterSubsystem` | `URafWaterSubsystem`: the two questions, the list of volumes, whether the world is underwater, the water physics volume, `raf.Water.Debug` and `raf.Water.List`. |
| `RafWaterPhysicsVolume` | `ARafWaterPhysicsVolume`: the water the engine's movement sees. |

Elsewhere, in `Source/Raf` unless the path starts elsewhere:

| File | What it does for water |
|---|---|
| `Config/DefaultEngine.ini` | The `AirVolume` object channel and preset. |
| `RafCharacterMovementComponent` | Swimming: four overrides and a cached water query (see Swimming). |
| `RafCharacter` | The swimming controls: `CrouchAction`, `DoSwimVertical`, `DoMove` along the camera, and Braking Deceleration Swimming. |
| `World/RafWorldGenerator.cpp` | Marks the world underwater while it plays. |
| `Vehicles/RafTestVehicle`, `Megastructures/RafGreyboxRoom` | An `AirVolume` with an `AirVolumeBox` under it. |
| `Megastructures/RafMegastructureModule` | The base of megastructure modules, whose Blueprints each carry an air volume (`BP_ResearchOutpost_AirlockExit`). |
| `Save/RafSaveSubsystem.cpp` | `ApplyPlayer` doesn't hold or re-base a player restored in water. |

Assets:

| Asset | What it is |
|---|---|
| `Content/Input/Actions/IA_Crouch` | A button with no triggers. Player Mappable Key Settings: Name `Crouch`, Display Name Crouch, Display Category Movement. |
| `Content/Input/IMC_Default` | `IA_Crouch` on C, and on the gamepad's right face button with Ignore Settings. |
| `BP_ThirdPersonCharacter` | Crouch Action set to `IA_Crouch`. |
| `Content/Characters/Mannequins/Rigs/IK_Mannequin` | The mannequin's IK Rig, auto-generated, for retargeting. |
| `Content/Characters/Mannequins/Anims/Swim/` | `MM_Swim_Idle` and `MM_Swim_Fwd`, retargeted from Mixamo's Treading Water and Swimming (FBX, 30 fps, In Place), looping, root locked; the Mixamo sources aren't kept, so redoing them means re-importing the FBXs and a new retargeter; `BS_Swim`, a 1D blend space on Speed 0-300. |
| `ABP_Unarmed` | The swim branch (see Animation). |

## How it works

### Where water is

`URafWaterSubsystem::IsInWater(Point)` follows the same rule on every machine:
1. **The point is inside one or more air volumes:** the volumes decide. Today a volume always says air. Once volumes flood, each says air above its own water surface, and air wins where volumes overlap.
2. **The point is inside none:** water if the world is underwater, air otherwise. The world generator marks its world underwater while it plays, so `Lvl_WorldGenTest` is water outside its air volumes and `Lvl_ThirdPerson` is dry.

There's no sea surface, so the biomes' sea level (`Source/Raf/World/Biomes.md`) doesn't matter here: above it is water too.

**Why air is the thing that's declared.** The world has no top, no bottom and no surface, so water is the default and needs no shape. Air exists only in built spaces. Those are already authored objects that move, replicate and save: vehicles and megastructures. Putting the knowledge on them means it travels with them for free.

**The second question.** `URafWaterSubsystem::FindAirVolumeAt(Point)` returns the air volume a point is inside, or nothing. This is what makes air volumes useful beyond swimming. A volume has identity, an owner (`ARafVehicle::FindVehicleOf(Volume)` gives the vehicle) and, later, state such as a water level or air quality. It follows the user's call that `IsInWater` only answers yes or no: anything more is a function of its own.

**Each caller picks its own point.**

| Caller | Point it asks about |
|---|---|
| Swimming | The capsule's center, as with the engine's physics volumes. It sits about 90 cm above the feet, so later a character wades in water below the waist and swims above it. |
| Breath, later | The eyes. |
| Underwater look and sound, later | The camera. |
| Drops and props, later | The body's center. |

**What the model guarantees.**
- **The answer depends only on the point and on where the volumes are.** Vehicles and rooms replicate with their volumes, so each machine answers from its own copy and nothing new replicates.
- **When volumes get state, the state replicates on the volume and the rule stays local.** A water level is a replicated property of the component. Clients keep answering from their own copy.
- **It is asked, not pushed.** Users poll at their own rate, and nothing subscribes to boundaries. Movement asks in every move, so a character who stands still notices rising water.
- **The engine's movement never sees air volumes.** It sees either one shapeless water physics volume or the level's default volume. Everything Raf-specific sits behind `GetPhysicsVolume()`.
- **One way to author air.** A shape counts only under a Raf Air Volume, so every volume can hold state later.

**How the pieces depend on each other.**

| Piece | Knows about | Is asked by |
|---|---|---|
| `URafAirVolumeComponent` | Its shapes, and later its water. | The subsystem. |
| `URafWaterSubsystem` | All volumes, whether the world is underwater, and the water physics volume. | The debug view, movement, Save, and every later user. |
| `ARafWorldGenerator` | Nothing new. It tells the subsystem the world is underwater. | |
| `URafCharacterMovementComponent` | The subsystem. | The engine's movement code, through four overrides. |
| `ARafCharacter` | Its movement mode, for input only. | Input. |

Nothing in Water depends on Vehicles, World or the character. Vehicles and rooms only add the component, and the dependency points one way.

### Air volumes

`URafAirVolumeComponent` shows in the Components panel as Raf Air Volume. It is a scene component, so it has a place in its owner's hierarchy and moves with it.
- **Its shapes are the primitives attached under it,** at any depth, that use the `AirVolume` preset: a Box, Sphere or Capsule Collision component, or a static mesh's simple collision (boxes, spheres, capsules and convex hulls; complex collision doesn't count). Several shapes make one volume, so an L-shaped room is two boxes under one component.
- **It registers with the water subsystem** when it begins play and leaves when it ends, on every machine.
- **`HasAirAt(Point)`** says whether it holds air at a point inside it. It always returns true for now.
- **It has no properties, replicates nothing and saves nothing yet.** It is the place that state will go.
- **It checks itself at `BeginPlay`** and warns in `LogRaf` when it has no shape, when a shape has no simple collision, or when a primitive attached under it doesn't use the preset.

**The channel and the preset.**
- **A new object channel, `AirVolume`** (`ECC_GameTraceChannel2`, default response Ignore). C++ names it `RafObjectChannel_AirVolume`, beside the component, as `RafTraceChannel_Interaction` sits beside the interactable interface.
- **A new preset, `AirVolume`:** query only, object type `AirVolume`, ignoring every channel, Interaction included. Nothing collides with it, walks on it, overlaps it or traces it by channel. Object queries for all object types (`AllObjects`, `AllDynamicObjects`, as radial damage uses) find it too, so other queries name their object types.
- **Why an object type of its own:** object-type queries ignore responses. As WorldDynamic, an air box would count as ground for the save system's ground check, and for any later query of that kind.
- **Under a vehicle's hull** the shapes sit below a scene component, which stops welding, so they move with the hull without joining its body or changing its mass. `ARafVehicle`'s `BeginPlay` checks pass, since the shapes have no physics collision.

**How a query runs.** The subsystem runs one overlap test for the `AirVolume` object type with a 1 cm sphere at the point. For each shape found, it walks up the attachment chain to the nearest `URafAirVolumeComponent`. A shape with no volume above it is ignored, with a warning in `LogRaf` the first time.
- `FindAirVolumeAt` returns the first volume found. Where two volumes overlap, either may come back.
- `IsInWater` asks every volume found, so it doesn't depend on the order.
- The cost is one scene query, whatever the number of volumes in the world.

**The test vehicle's and greybox room's volumes.** `ARafTestVehicle` and `ARafGreyboxRoom` get the same pair of components, created in their constructors.

| | `ARafTestVehicle` | `ARafGreyboxRoom` |
|---|---|---|
| Raf Air Volume, named `AirVolume` | Attached to the hull. | Attached to `Root`. |
| Box Collision under it, named `AirVolumeBox` | Preset `AirVolume`. | Preset `AirVolume`, Movable like the room's other pieces. |
| Box extent | (620, 320, 180): 12.4 × 6.4 × 3.6 m. | The same. |
| Box location | (0, 0, 0), the middle of the room. | (0, 0, 220): floor 40 plus half the height. |

The box reaches the outside of the walls sideways and stops at the floor's top and the roof's underside. A character walking out through the doorway is in water once its center passes the wall's outer face. A swimmer pressed against the closed door stays 15 cm short of the box (`BP_ThirdPersonCharacter`'s capsule has a 35 cm radius), and a character walking inside keeps its center at least 55 cm from the box's faces, so nothing flickers there.

### Swimming

Swimming is the engine's own `MOVE_Swimming`, predicted and corrected like any movement mode. Physics volumes are level brushes, so a vehicle can't carry one. Raf instead tells the engine about water through the movement component.

| Step | Who does it | What happens |
|---|---|---|
| The water the engine sees | `URafWaterSubsystem`, when play starts | Spawns one `ARafWaterPhysicsVolume` on each machine: a default physics volume with Water Volume on and no shape. It isn't replicated or saved, and the engine's own volume checks skip it. |
| Where the character is | `URafCharacterMovementComponent::GetPhysicsVolume` | Returns that volume while the capsule's center is in water, and the engine's answer otherwise. The engine's checks then see the water: possession, release after a held restore, landing, teleports. |
| Starting to swim | `UpdateCharacterStateBeforeMovement`, at the start of every move | On the server and the owning client, a walking or falling character in water switches to swimming. Its speed is capped at Max Swim Speed then, so one who walks or falls in also stops within about a meter. Other players' copies take the mode the server replicates. |
| Stopping | The engine's `PhysSwimming` | After its move it finds no water volume and switches to falling. The character drops to the floor and walks. |
| Hanging still | `ImmersionDepth` | Returns 1 in water: there's no surface, so a swimmer is always fully under. At Buoyancy 1 the water cancels gravity. |
| Staying upright | `ComputeOrientToMovementRotation` | While swimming, the character turns toward the level part of its acceleration and keeps its heading when there is none. Without this, swimming straight up or down turns the character to face +X. |

The movement component asks the subsystem at most once per frame and capsule position, and reuses the answer for the many times the engine calls `GetPhysicsVolume` in a move.

In `Lvl_WorldGenTest`, players swim everywhere outside the test vehicle and the rooms, a vehicle's roof included, and can swim to the floating rooms. `Lvl_ThirdPerson` has no water.

**Controls.**
- **Forward follows the camera.** While swimming, `ARafCharacter::DoMove` moves forward along the control rotation, pitch included. Sideways stays level.
- **Up and down.** Holding Jump moves a swimmer straight up, and holding Crouch straight down. Both call `DoSwimVertical`, which adds movement input along world up while the character swims. `IA_Jump` has Pressed and Released triggers, so a held Jump reports Ongoing rather than Triggered: `ARafCharacter` binds both events and skips the release.
- **Jump keeps its own binding.** The engine doesn't jump a swimmer, so nothing conflicts.
- **Crouch** is `IA_Crouch`: C on the keyboard, the right face button on a gamepad, and rebindable as Crouch under Movement. On foot it does nothing yet.

**Animation,** in `ABP_Unarmed`:
- **Variables:** `UpdateSwimming`, called at the end of the update event, sets `IsSwimming` from the movement component, `SwimSpeed` (the full 3D velocity) and `SwimPitch`, the velocity's angle above level, eased with `SwimPitchInterpSpeed` (5) and 0 below 20 cm/s.
- **Branch:** a Blend Poses by bool on `IsSwimming` after Main States, before the climbing one (see the Climbing README) and the montage slot, blends in 0.25 s each way. Swimming plays `BS_Swim` by `SwimSpeed` at Play Rate 1.12, so jump, fall and land don't play in water. Main States doesn't tick while swimming and picks up where it was.
- **Tilt and height:** a Transform (Modify) Bone on `pelvis`, additive in component space, rotates the body by `SwimPitch` (`SwimBodyRotation`) and lifts it by `SwimHeightOffset` (25 cm, `SwimBodyOffset`), both scaled by speed over Max Swim Speed. So hovering is upright, and the forward clip, whose pelvis is about 30 cm lower, sits on the capsule.
- **Foot IK** is off while swimming, and in Raf's custom movement modes (climbing, `Source/Raf/Climbing`): `FootIKAlpha` drives the Control Rig node's Alpha.
- **Nothing new replicates.** Other players' copies read the replicated movement mode and velocity.

**Tuning** stays on the engine's own properties, on the character's movement component. `BP_ThirdPersonCharacter` overrides none of them.

| Property | Value | Note |
|---|---|---|
| Max Swim Speed | 300 cm/s | The engine's default. |
| Braking Deceleration Swimming | 400 cm/s² | Set in `ARafCharacter`'s constructor; the engine's default is 0. With Default Fluid Friction 0.3, a swimmer at full speed stops in about 0.9 m and 0.65 s. |
| Buoyancy | 1 | A requirement, not tuning: it is what makes idle swimmers hang still. |
| Can Swim | On | A requirement. |
| Default Fluid Friction | 0.3 | Project Settings > Engine > Physics. |

**The engine underneath (5.8),** in `CharacterMovementComponent.cpp` unless the table says otherwise:

| Fact | Why it matters |
|---|---|
| `GetPhysicsVolume()` and `IsInWater()` are virtual, and `APawn::GetPhysicsVolume()` forwards to the movement component (`MovementComponent.h`, `Pawn.cpp`). | Raf can tell the engine a character is in water without a placed volume. |
| Swimming reads `GetPhysicsVolume()->bWaterVolume` directly in `PhysSwimming`, `Swim` and `ImmersionDepth`. `SetDefaultMovementMode`, `SetPostLandedPhysics` and `OnTeleported` read `IsInWater()`. | One override covers possession, landing, teleports and leaving the water. |
| `PhysSwimming` ends with: no water volume and still swimming, so switch to falling. | Leaving water needs no Raf code. |
| Walking or falling into a placed water volume starts swimming through `PhysicsVolumeChanged`. | Nothing fires for Raf's water, so Raf starts swimming itself. |
| `UpdateCharacterStateBeforeMovement` runs at the start of `PerformMovement` (server moves, the owning client's moves and its replays) and of `SimulateMovement`. | The place to start swimming inside the predicted move. |
| `ShouldRemainVertical()` is false while swimming, and `ComputeOrientToMovementRotation` turns the character toward its acceleration. | Acceleration straight up has no heading, hence the override. |
| `ConstrainInputAcceleration` drops vertical input only while walking or falling, and `CanAttemptJump` is false while swimming. | Vertical swim input is plain movement input, and Jump's own binding can stay. |
| `OnMovementModeChanged` clears the movement base when a character starts swimming, and hands over the base's velocity only when it starts falling. | Swimming out of a moving vehicle keeps none of its speed (see Not done yet). |
| `UWorld::AddPhysicsVolume` skips subclasses of `ADefaultPhysicsVolume` (`World.cpp`). | The shapeless water volume costs nothing per move. |

### Who runs what

- **Every machine** has the same air volumes and the same rule, and its own water physics volume. Nothing new replicates.
- **The server and the owning client** both ask during each move, so swimming is predicted. Where they disagree, as at the doorway of a moving vehicle, the server's movement mode wins through an ordinary correction.
- **Other players,** late joiners included, see swimming through the character's replicated movement mode.
- **Input** runs on the local player's machine and reads the locally predicted mode.

### Saving

Nothing new is saved. A player restored in water swims, so `URafSaveSubsystem` neither holds them waiting for ground nor bases them on a vehicle. It can trust the answer when it asks: `ARafGameMode::StartPlay` begins play for every actor before anything is restored, so the world is already marked underwater, and a loaded world brings back its vehicles and rooms before its players.

### Debugging

`raf.Water.Debug 1` draws, from this machine's state:
- every registered volume's shapes, labeled with the owner's and the component's name
- above each character, `air` or `water` (with the volume it's in), its movement mode and its net role

`raf.Water.List` logs the same to `LogRaf` with `[host]` or `[client]` in front, for tests that read the log through Unreal MCP.

## Making content

Give each submarine segment and each room an air volume:
1. Add a **Raf Air Volume** component under the vehicle's hull, or the structure's root.
2. Under it, add a Box, Sphere or Capsule Collision component that fills the inside, and set its Collision Presets to `AirVolume`. For other shapes, use a static mesh with simple collision, the `AirVolume` preset and **Visible** unticked, so it doesn't flicker against the walls in the editor.

In a level with a world generator, a segment or room without one is full of water.

A megastructure module (`Source/Raf/Megastructures/README.md`) carries its own air volume, under its root. Its shapes reach its connection holes, so the air of two joined modules touches.

Flooding will rely on these rules, so they hold from the first volume:
1. **One air volume per space that doors can close off:** each submarine segment and each room, not one for a whole submarine. A volume will have one water level.
2. **Shapes fill the inside out to the outside face of the walls,** so a doorway is the water's edge. Vertically they run from the floor's top to the ceiling's underside, so the roof and the underside are in water.
3. **Neighbouring volumes' shapes touch or overlap** where players pass between them. A gap is water.
4. **A shape counts only under a Raf Air Volume.** The preset alone does nothing.
5. **Name the component for its space** (`AirVolume` in a single room, `AirVolume_Bridge` in a submarine). Its name will key its saved state, so from the day volumes save anything, a rename loses that state.
6. **A static mesh shape** needs simple collision and **Visible** unticked.

A new pawn swims like players if it derives from `ARafCharacter`. Otherwise it needs `URafCharacterMovementComponent`, swapped in as for riding (`Source/Raf/Vehicles/README.md`), and what `ARafCharacter` adds: Braking Deceleration Swimming, `DoMove` and `DoSwimVertical`.

## Flooding

Flooding isn't built. It can be added later by filling in places that already exist, without re-authoring content or changing how the other systems ask about water.

| Flooding will need | Where it goes | What's already there |
|---|---|---|
| A water level per segment | A replicated, `SaveGame` property on `URafAirVolumeComponent` (0 to 1), with a RepNotify the host also runs, and `OnRafLoaded` doing the same after a load. The component turns replication on by default then. | One volume per closable space. The volume's identity. Its save path: vehicles save their components' fields through `Save`, and megastructures by region, both under the component's name. |
| Water at a point inside a volume | `HasAirAt(Point)` compares the point with the volume's water surface, a level plane in the world. | Every caller already goes through `IsInWater`, which asks `HasAirAt`. |
| Swimmers at a surface | `URafCharacterMovementComponent::ImmersionDepth()` measures the capsule against the surface. At Buoyancy 1 the engine holds a swimmer where it returns 1, so it returns more below a float line and less above it. | The override exists and returns 1. |
| A standing character starts to swim when water rises | Nothing new. | Movement asks in every move, whether or not the character moves. |
| Water moving between segments and in from the sea | New opening components (a door, a hatch, a breach) that name the two volumes they join, or one volume and the sea. The server steps the flow in the subsystem's tick. | The subsystem has the list of volumes and already ticks. |
| Airlocks that fill when opened | A volume, two doors and a controller that drives the volume's level. | Nothing else is needed. |
| Swimming inside a moving, flooded segment | The movement component bases a swimmer on the hull while the volume around it belongs to a vehicle. | `FindAirVolumeAt` gives the volume, `ARafVehicle::FindVehicleOf` its vehicle, and the start-of-move hook is where it happens. |
| A flooded vehicle is heavier | A force at each volume's center from its replicated level, applied on every machine, as part thrust is. | The state is on the volume, so every machine has it. |
| A visible water surface, sound | Cosmetics that read the level at `BeginPlay` and follow its RepNotify. | Nothing else is needed. |
| Air pockets that aren't part of a vehicle or structure | An actor with a Raf Air Volume, Replicates on and a Raf Save. | The component doesn't care what owns it. |

**What flooding will not require:**
- Re-authoring air volumes on vehicles and rooms.
- A change to `IsInWater`, `FindAirVolumeAt` or anything that calls them.
- A change to how swimming starts and stops.
- A new collision channel or preset.
- Moving files between systems.

**What will change for players then.** These are behavior changes by design, and the user's calls when flooding is planned:
- **A doorway is the water's edge today.** A dry room with an open door to the sea stays dry. With flooding, that door lets water in unless something holds it back.
- **Openings in the floor** (moon pools) and what keeps air in them.
- **How fast segments flood,** and what the crew can do about it.

**What is left for the flooding design,** since any choice now would be a guess:
- **The water surface in a tilted vehicle.** A level plane cut through rotated shapes needs the volume's geometry to turn a fill fraction into a height. This stays inside `HasAirAt`.
- **Which volume wins where two overlap.** `IsInWater` already uses "air wins", which doesn't depend on order. `FindAirVolumeAt` returns either, which is fine for a label and may need a rule for gameplay.

## Other users of air volumes

Air volumes aren't only for swimming. This table lists who is expected to ask, so the two questions can be checked against real uses. The first three are built.

| User | Asks | About which point | Runs where |
|---|---|---|---|
| Swimming | `IsInWater` | The capsule's center | Server and owning client, every move |
| Save: waiting for ground | `IsInWater` | The restored pawn's location | Server, once per restored player |
| Debug view | Both questions, and the list of volumes | Every character | Each machine, while the variable is on |
| Breath and oxygen | `IsInWater` for the head; `FindAirVolumeAt` for the air a player breathes | The eyes | Server, with the meter replicated on the player |
| Underwater look and sound (the biomes' phase 3, water by depth) | `IsInWater` | The camera | Local machine, every frame |
| Flooding | The list of volumes and each one's level | | Server, in the subsystem's tick |
| Inside or outside a vehicle | `FindAirVolumeAt`, then `ARafVehicle::FindVehicleOf` | The pawn | Any machine |
| HUD: the segment a player is in, and its state | `FindAirVolumeAt` | The pawn | Local machine |
| Drops and props that float or sink | `IsInWater` | The body's center | Every machine, from the same rule |
| Devices that need air or water, or fail when wet | `IsInWater` | The device | Every machine, from replicated state |
| Creatures that stay in water | `IsInWater` | Their targets and path points | Server |
| Spawning new players in air | `IsInWater` | The spawn point | Server |

What this shows:
- **Every use fits one of the two questions.** None needs the engine's physics volumes, a collision event or a new channel.
- **Each user picks its own point and its own rate.** The subsystem keeps no per-user state.
- **Inside or outside a vehicle gets a better answer than riding gives.** The Vehicles README warns against keying gameplay on riding until its gap with crewmates is fixed. An air volume doesn't have that gap.

Nothing is pushed today. When a user needs to follow changes, two patterns cover it:
- **A character entering or leaving water** already has an engine event: the movement mode changes, and `ACharacter` broadcasts it on every machine.
- **A character changing air volume** would get a small reporting component on the character, as `URafVehiclePassengerComponent` reports the vehicle. It isn't built, since nothing needs it yet.

## Testing

There are no automated tests, so the user verifies in PIE. Both tests run in `Lvl_WorldGenTest` with Net Mode "Play As Listen Server" and 2 players unless a step says otherwise. Turn Editor Preferences > General > Raf Save > Save In PIE off, so each run starts fresh, except where a step turns it on. After each test, read `LogRaf` before asking what the user saw.

### Air volumes

1. Run `raf.Debug.ExecOn 0 raf.Water.Debug 1`. Both windows draw the same green box around the test vehicle's room, and every character's label reads air with the volume's name.
2. Inside the test vehicle, Interact still closes and opens the door, and the camera doesn't pull in.
3. A player starts an engine with Interact. While the vehicle moves and turns, both players walk and jump aboard as before: the labels stay air in both windows, and the box stays on the hull.
4. The client walks out through the open back door. In both windows its label turns to water as its center passes the outside of the wall, and it swims.
5. Both players swim up to the outpost placed about 10 m above the vehicles and in through the greybox room's open hatch. In both windows, boxes fill each module of the outpost and reach out of its openings, and both labels read air with the greybox room's volume. The client walks through the hatch into the corridor: its label stays air and changes to the corridor's volume.
6. In `Lvl_ThirdPerson`, every label reads air: with the volume's name inside the test vehicle, and without one outside.
7. `LogRaf` has no warning from an air volume.

### Swimming

First check, through Unreal MCP, that `BP_ThirdPersonCharacter`'s movement component doesn't override Braking Deceleration Swimming, Buoyancy, Can Swim, Max Swim Speed or Rotation Rate.

| Step | Do | The host and the client should see |
|---|---|---|
| 1 | Both players spawn inside the test vehicle. Each walks out through the open back door. | They walk inside and swim outside. Letting go, they stop within about a meter and hang still. Holding forward moves them where the camera looks, up and down included, and strafing stays level. Each window shows the other player the same way. |
| 2 | Hold Jump, then Crouch (C), without moving otherwise. | Jump moves the swimmer straight up, head first, and Crouch straight down, head first. Letting go, the body turns upright again. |
| 3 | Swim back in through the door. | The player drops to the floor and walks. With `raf.Water.Debug 1`, both windows draw the same volume and agree on each character. |
| 4 | The host swims outside the back door while the client leaves and joins again. | The client sees the host swimming. |
| 5 | Start the test vehicle's engines. Run `NetEmulation.PktLag 50` and `p.NetShowCorrections 1` in each window. Walk around inside while it moves, then walk the client out through the back door. | Everyone keeps walking inside, and jumping lands without a lurch. The client swims and is left behind, with at most a correction at the doorway, and the host sees it swim. |
| 6 | The host swims into the placed outpost's room and walks through the hatch into the corridor. | Walking all the way, the joint included. |
| 7 | Turn Save In PIE on. Swim out of the test vehicle, stop, and end play. Play again. | The player is back where they were and swims at once. The log has no `waits for the terrain under it` line for them. |
| 8 | Open `Lvl_ThirdPerson`. | Everything walks as before, and Crouch does nothing. |
| 9 | Open the settings screen's Controls tab. Rebind Crouch, apply, and swim. Then Reset to Defaults and Apply. | Crouch (C) is listed after Jump. The new key moves a swimmer down, and C no longer does. |

### What the tests don't cover

- **Steam and packaged builds.** Single-process PIE is the gameplay test here, as for the other systems.
- **Many swimmers.** Only a single query's cost was measured (see Not done yet).

## Not done yet

- **Flooding** (the user's call: later). Nothing floods yet, and Flooding says where it will go.
- **Airlocks** that fill with water when opened (the user's call). Until then, a doorway is the water's edge.
- **Leaving a moving vehicle into water** keeps none of its speed, since starting to swim always ends riding (the Vehicles README's "Swimming out of a moving vehicle").
- **A moving vehicle and swimmers outside it.** The hull ignores pawns, so a moving vehicle is expected to pass over a swimmer, whose own movement then pushes it out of the walls. This isn't tested. Nothing for now outside a moving submarine (the user's call).
- **Crouch on foot** does nothing yet.
- **A sea surface** (the user's call: players can't reach it).
- **Many swimmers.** Each costs one scene query per frame and position, about 0.3 µs measured headless with two volumes and the terrain loaded. Measure again once creatures swim; the cache in `IsCenterInWater` is the place to coarsen it.
- **Breath and oxygen, the underwater look and sound, floating drops and the other later users** in Other users of air volumes.
