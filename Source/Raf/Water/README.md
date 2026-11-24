# Water

Where water is, and where air is. Air is declared: each submarine segment and each room of a structure carries an air volume. In a level with a world generator, everything outside them is water. Any system can ask whether a point is in water and which air volume it's in. Swimming is the first to ask: players swim in water and walk where there's air.

**Planned, not built yet.** Only the calls below are the user's; the rest is the proposed implementation. It was read against the code at `82751b1` and the 5.8 engine source, and not compiled or run (see How sure this is).

## The user's calls

- **No sea surface:** players can't reach it (2026-11-18).
- **Air volumes are submarine segments,** of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside (2026-11-18).
- **Air volumes are for more than swimming:** other features will use them (2026-11-24).
- **Flooding** (segments that fill with water, so players inside must swim) comes later, and must fit without redoing this. It isn't part of this plan (2026-11-24).
- **Openings:** there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends (2026-11-24).
- **Steering:** swimmers go where the camera looks (2026-11-18). Jump and Crouch move them up and down (2026-11-24).
- **Buoyancy:** idle swimmers hang still (2026-11-18).
- **Stopping:** a swimmer who lets go stops within about a meter (2026-11-24).
- **Outside a moving submarine:** nothing for now (2026-11-18).
- **Drops** aren't part of this plan: they behave in water as in air (2026-11-24).
- **`IsInWater`** answers only yes or no. A feature that needs more gets a function of its own (2026-11-24).

## What gets built

Two phases, one pull request each. Phase 1 changes nothing players notice, and the debug view alone verifies it. Phase 2 turns swimming on.

| Phase | What | Done when |
|---|---|---|
| 1. Water base | The `AirVolume` channel and preset, `URafAirVolumeComponent`, `URafWaterSubsystem` with both questions and the debug view, and air volumes on the two greybox rooms. | Both PIE windows draw the same volumes, and each character's label flips between air and water at the doorway. Movement is unchanged. |
| 2. Swimming | The water physics volume, the movement hooks, the controls, the Crouch action, and restored players who float. | The phase 2 test under Testing passes for the host and a client. |

Flooding isn't built: the Flooding section says where each part of it will go, and Other users of air volumes does the same for breath, the underwater look and the rest.

## Files

New, in this folder:

| File | Phase | What it is |
|---|---|---|
| `RafAirVolumeComponent` | 1 | `URafAirVolumeComponent`, the `RafObjectChannel_AirVolume` constant and the preset's name. |
| `RafWaterSubsystem` | 1 | `URafWaterSubsystem`: the two questions, the list of volumes, whether the world is underwater, `raf.Water.Debug`. In phase 2 it also spawns the water physics volume. |
| `RafWaterPhysicsVolume` | 2 | `ARafWaterPhysicsVolume`: the water the engine's movement sees. |

Changed code, in `Source/Raf` unless the path starts elsewhere:

| File | Phase | Change |
|---|---|---|
| `Config/DefaultEngine.ini` | 1 | The `AirVolume` object channel and preset. |
| `Raf.Build.cs` | 1 | `"Raf/Water"` in `PublicIncludePaths`. |
| `World/RafWorldGenerator.cpp` | 1 | `BeginPlay` marks the world underwater, and `EndPlay` clears it. |
| `Vehicles/RafGreyboxVehicle` | 1 | An `AirVolume` component with an `AirVolumeBox` under it. |
| `World/RafGreyboxRoom` | 1 | The same. |
| `RafCharacterMovementComponent` | 2 | Four overrides and the cached water query. |
| `RafCharacter` | 2 | `CrouchAction`, two bindings, `DoMove`, `DoSwimVertical`, Braking Deceleration Swimming. |
| `Save/RafSaveSubsystem.cpp` | 2 | `ApplyPlayer` doesn't hold a player who is in water. |
| `World/RafWorldDebug.cpp` | 2 | `raf.World.GoToMegastructure`'s help no longer says that it or noclip is how players get into a room: they can swim there now. |

Assets, through Unreal MCP, all in phase 2:

| Asset | Change |
|---|---|
| `Content/Input/Actions/IA_Crouch` | New, a button like `IA_Jump`. Player Mappable Key Settings: Name `Crouch`, Display Name Crouch, and `IA_Jump`'s Display Category (the Settings README's "A new rebindable action"). |
| `Content/Input/IMC_Default` | `IA_Crouch` on C, and on the gamepad's right face button with Ignore Settings. |
| `BP_ThirdPersonCharacter` | Crouch Action set to `IA_Crouch`. |
| `WBP_Settings` | `Crouch` after `Jump` in Key Binding Order. |

Read these first, and don't change them. The plan counts on both:
- `IA_Jump` and its mappings have no Pressed or Released trigger, so `Triggered` fires every frame while held.
- `BP_ThirdPersonCharacter`'s movement component doesn't override Braking Deceleration Swimming, Buoyancy, Can Swim, Max Swim Speed or Rotation Rate.

Docs, each changed in the phase that makes it untrue:

| Doc | Phase | What changes |
|---|---|---|
| This README | 1, 2 | After phase 1, the Water base reads as built, swimming is still marked as planned, and Plan keeps only phase 2. After phase 2, it is the system's README: no What gets built, Plan or How sure this is, and what's still open is under Not done yet. |
| `.claude/rules/Water.md` | 1, 2 | The text below. After phase 1, its Swimming bullet is marked as planned. |
| `AGENTS.md`, under Systems | 1, 2 | The Water line's note. After phase 1 it says only that swimming is planned, and after phase 2 it is gone. |
| `Source/Raf/ConsoleCommands.md` | 1 | `raf.Water.Debug`: a row in the table and a Water section. |
| Vehicles rules and README | 1 | Collision under the hull: an air volume's shapes use `AirVolume`, where both now say the rest is `NoCollision`. Making a vehicle gains a step: a Raf Air Volume for each segment. |
| World rules and README | 1 | Where they describe megastructure classes: a room needs a Raf Air Volume, or it is full of water. |
| `Source/Raf/ConsoleCommands.md` | 2 | `raf.World.GoToMegastructure`'s entry, changed like its help text. |
| Vehicles rules and README | 2 | Riding on the roof, and "riding needs nothing else" in Making a vehicle, hold only where there's air. |
| World README | 2 | "Getting into rooms" under Not done yet, and the Plan's open question about it: players swim there. The far chunks test: a client 150 m from the host swims. "Holding players until the ground exists": players in water don't fall. |
| Save rules and README | 2 | Waiting for ground: players restored in water aren't held. "Holding new players" under Not done yet matters only in air. The README's Generated terrain test: its host swims and doesn't wait. |
| Inventory README | 2 | Its drops test needs ground to walk on, so it runs in `Lvl_ThirdPerson`. |
| Settings rules and README | 2 | Crouch joins the rebindable keys: the rules' list of actions, the README's key table and its Controls test. |

The rules file once both phases are built:

```markdown
---
paths:
  - "Source/Raf/Water/**"
  - "Source/Raf/RafCharacterMovementComponent.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Vehicles/RafGreyboxVehicle.*"
  - "Source/Raf/World/RafGreyboxRoom.*"
  - "Source/Raf/World/RafWorldGenerator.*"
  - "Source/Raf/Save/RafSaveSubsystem.cpp"
  - "Config/DefaultEngine.ini"
---

# Water

- **The user's calls:** (the list from this README, with its dates)
- **Ask `URafWaterSubsystem`:** `IsInWater(Point)` and `FindAirVolumeAt(Point)`, with the point that matters to the feature: the capsule's center for movement, the eyes for breath, the camera for the look. Don't use physics volumes, overlap events or the `AirVolume` channel directly.
- **Air is declared:** a Raf Air Volume (`URafAirVolumeComponent`) with shapes under it that use the `AirVolume` preset (`ECC_GameTraceChannel2`, `RafObjectChannel_AirVolume`). One per space that doors can close off. Shapes reach the outside of the walls, and neighbours touch or overlap. In a level with a world generator, an inside without one is full of water.
- **Names:** a volume's component name will key its saved state.
- **Swimming** is the engine's `MOVE_Swimming`. `URafCharacterMovementComponent::GetPhysicsVolume` returns `ARafWaterPhysicsVolume` while the capsule's center is in water, and each move on the server and the owning client starts a walking or falling character in water swimming. Buoyancy 1 and Can Swim are requirements.
- **Flooding isn't built.** A volume's water goes in `HasAirAt`, and a swimmer's surface in `ImmersionDepth` (the README's Flooding).
```

## How it works

### Where water is

`URafWaterSubsystem::IsInWater(Point)` follows the same rule on every machine:
1. **The point is inside one or more air volumes:** the volumes decide. Today a volume always says air. Once volumes flood, each says air above its own water surface, and air wins where volumes overlap.
2. **The point is inside none:** water if the world is underwater, air otherwise. The world generator marks its world underwater while it plays, so `Lvl_WorldGenTest` is water outside its air volumes and `Lvl_ThirdPerson` is dry.

There's no sea surface, so the Biomes' sea level doesn't matter here: above it is water too.

**Why air is the thing that's declared.** The world has no top, no bottom and no surface, so water is the default and needs no shape. Air exists only in built spaces. Those are already authored objects that move, replicate and save: vehicles and megastructures. Putting the knowledge on them means it travels with them for free.

**The second question.** `URafWaterSubsystem::FindAirVolumeAt(Point)` returns the air volume a point is inside, or nothing. This is what makes air volumes useful beyond swimming. A volume has identity, an owner (`ARafVehicle::FindVehicleOf(Volume)` gives the vehicle) and, later, state such as a water level or air quality. It follows the user's call that `IsInWater` only answers yes or no: anything more is a function of its own.

**Each caller picks its own point.**

| Caller | Point it asks about |
|---|---|
| Swimming | The capsule's center, as with the engine's physics volumes. It sits about 96 cm above the feet, so later a character wades in water below the waist and swims above it. |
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
| `URafWaterSubsystem` | All volumes, whether the world is underwater, the water physics volume. | Movement, Save, the debug view, and every later user. |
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
- **It checks itself at `BeginPlay`** and warns in `LogRaf` when it has no shape, or when a primitive attached under it doesn't use the preset.

**The channel and the preset.**
- **A new object channel, `AirVolume`** (`ECC_GameTraceChannel2`, default response Ignore). C++ names it `RafObjectChannel_AirVolume`, beside the component, as `RafTraceChannel_Interaction` sits beside the interactable interface.
- **A new preset, `AirVolume`:** query only, object type `AirVolume`, ignoring every channel, Interaction included. Nothing collides with it, walks on it, overlaps it or traces it. Only the water subsystem's own query finds it.
- **Why an object type of its own:** object-type queries ignore responses. As WorldDynamic, an air box would count as ground for the save system's ground check, and for any later query of that kind.
- **Under a vehicle's hull** the shapes sit below a scene component, which stops welding, so they move with the hull without joining its body or changing its mass. `ARafVehicle`'s `BeginPlay` checks pass, since the shapes have no physics collision.

**How a query runs.** The subsystem runs one overlap test for the `AirVolume` object type with a 1 cm sphere at the point. For each shape found, it walks up the attachment chain to the nearest `URafAirVolumeComponent`. A shape with no volume above it is ignored.
- `FindAirVolumeAt` returns the first volume found. Where two volumes overlap, either may come back.
- `IsInWater` asks every volume found, so it doesn't depend on the order.
- The cost is one scene query, whatever the number of volumes in the world.

**The greybox volumes.** `ARafGreyboxVehicle` and `ARafGreyboxRoom` get the same pair of components, created in their constructors.

| | `ARafGreyboxVehicle` | `ARafGreyboxRoom` |
|---|---|---|
| Raf Air Volume, named `AirVolume` | Attached to the hull. | Attached to `Root`. |
| Box Collision under it, named `AirVolumeBox` | Preset `AirVolume`. | Preset `AirVolume`, Movable like the room's other pieces. |
| Box extent | (620, 320, 180): 12.4 × 6.4 × 3.6 m. | The same. |
| Box location | (0, 0, 0), the middle of the room. | (0, 0, 220): floor 40 plus half the height. |

The box reaches the outside of the walls sideways and stops at the floor's top and the roof's underside. A character walking out through the doorway is in water once its center passes the wall's outer face. A swimmer pressed against the closed door stays 22 cm short of the box, so nothing flickers there.

### Swimming

Swimming is the engine's own `MOVE_Swimming`, predicted and corrected like any movement mode. Physics volumes are level brushes, so a vehicle can't carry one. Raf instead tells the engine about water through the movement component.

| Step | Who does it | What happens |
|---|---|---|
| The water the engine sees | `URafWaterSubsystem`, when play starts | Spawns one `ARafWaterPhysicsVolume` on each machine: a default physics volume with Water Volume on and no shape. It isn't replicated or saved, and the engine's own volume checks skip it. |
| Where the character is | `URafCharacterMovementComponent::GetPhysicsVolume` | Returns that volume while the capsule's center is in water, and the engine's answer otherwise. The engine's checks then see the water: possession, release after a held restore, landing, teleports. |
| Starting to swim | `UpdateCharacterStateBeforeMovement`, at the start of every move | On the server and the owning client, a walking or falling character in water switches to swimming. Other players' copies take the mode the server replicates. |
| Stopping | The engine's `PhysSwimming` | After its move it finds no water volume and switches to falling. The character drops to the floor and walks. |
| Hanging still | `ImmersionDepth` | Returns 1 in water: there's no surface, so a swimmer is always fully under. At Buoyancy 1 the water cancels gravity. |
| Staying upright | `ComputeOrientToMovementRotation` | While swimming, the character turns toward the level part of its acceleration and keeps its heading when there is none. Without this, swimming straight up or down turns the character to face +X. |

The movement component asks the subsystem at most once per frame and capsule position, and reuses the answer for the many times the engine calls `GetPhysicsVolume` in a move.

**Controls.**
- **Forward follows the camera.** While swimming, `ARafCharacter::DoMove` moves forward along the control rotation, pitch included. Sideways stays level.
- **Up and down.** Holding Jump moves a swimmer straight up, and holding Crouch straight down. Both call a new `DoSwimVertical`, which adds movement input along world up while the character swims.
- **Jump keeps its own binding.** The engine doesn't jump a swimmer, so nothing conflicts.
- **Crouch is a new action,** `IA_Crouch`: C on the keyboard, the right face button on a gamepad, and rebindable as Crouch under Movement. On foot it does nothing yet.

**Tuning** stays on the engine's own properties, on the character's movement component.

| Property | Value | Note |
|---|---|---|
| Max Swim Speed | 300 cm/s | The engine's default. |
| Braking Deceleration Swimming | 400 cm/s² | Set in `ARafCharacter`'s constructor; the engine's default is 0. With Default Fluid Friction 0.3, a swimmer at full speed stops in about 0.9 m and 0.65 s. |
| Buoyancy | 1 | A requirement, not tuning: it is what makes idle swimmers hang still. |
| Can Swim | On | A requirement. |
| Default Fluid Friction | 0.3 | Project Settings > Engine > Physics. |

### Who runs what

- **Every machine** has the same air volumes, the same rule and its own water physics volume. Nothing new replicates.
- **The server and the owning client** both ask during each move, so swimming is predicted. Where they disagree, as at the doorway of a moving vehicle, the server's movement mode wins through an ordinary correction.
- **Other players,** late joiners included, see swimming through the character's replicated movement mode.
- **Input** runs on the local player's machine and reads the locally predicted mode.

### Saving

Nothing new is saved. A player restored in water floats, so `URafSaveSubsystem` doesn't hold them waiting for ground. It can trust the answer when it asks: `ARafGameMode::StartPlay` begins play for every actor before anything is restored, so the world is already marked underwater, and a loaded world brings back its vehicles and rooms before its players.

### Debugging

`raf.Water.Debug 1` draws, from this machine's state:
- every registered volume's shapes, labeled with the owner's and the component's name
- above each character, `air (<volume>)` or `water`, its movement mode and its net role

## Making content

Give each submarine segment and each room an air volume:
1. Add a **Raf Air Volume** component under the vehicle's hull, or the structure's root.
2. Under it, add a Box, Sphere or Capsule Collision component that fills the inside, and set its Collision Presets to `AirVolume`. For other shapes, use a static mesh with simple collision, the `AirVolume` preset and Hidden in Game ticked.

In a level with a world generator, a segment or room without one is full of water.

Flooding will rely on these rules, so they hold from the first volume:
1. **One air volume per space that doors can close off:** each submarine segment and each room, not one for a whole submarine. A volume will have one water level.
2. **Shapes fill the inside out to the outside face of the walls,** so a doorway is the water's edge. Vertically they run from the floor's top to the ceiling's underside, so the roof and the underside are in water.
3. **Neighbouring volumes' shapes touch or overlap** where players pass between them. A gap is water.
4. **A shape counts only under a Raf Air Volume.** The preset alone does nothing.
5. **Name the component for its space** (`AirVolume` in a single room, `AirVolume_Bridge` in a submarine). Its name will key its saved state, so from the day volumes save anything, a rename loses that state.
6. **A static mesh shape** needs simple collision and Hidden in Game.

## What changes for players

Phase 1 changes nothing players notice. With phase 2:
- In `Lvl_WorldGenTest`, players swim everywhere outside the greybox vehicle and the rooms. They still spawn inside the greybox, at the Player Start, and walk there. They can swim to the floating rooms, and they can't stand on a vehicle's roof any more.
- In water, Jump moves swimmers up and the new Crouch key (C) moves them down. Crouch shows after Jump on the settings screen's Controls tab, and does nothing on foot yet.
- Walking, jumping and riding inside the greybox vehicle and rooms stay as they are, and so does all of `Lvl_ThirdPerson`.
- Swimmers use the walking animations: the template's anim Blueprint has none for swimming.

## Flooding

Flooding isn't built by this plan. It can be added later by filling in places that already exist, without re-authoring content or changing how the other systems ask about water.

| Flooding will need | Where it goes | What this plan already fixes |
|---|---|---|
| A water level per segment | A replicated, `SaveGame` property on `URafAirVolumeComponent` (0 to 1), with a RepNotify the host also runs, and `OnRafLoaded` doing the same after a load. The component turns replication on by default then. | One volume per closable space. The volume's identity. Its save path: vehicles save their components' fields through `Save`, and megastructures by region, both under the component's name. |
| Water at a point inside a volume | `HasAirAt(Point)` compares the point with the volume's water surface, a level plane in the world. | Every caller already goes through `IsInWater`, which asks `HasAirAt`. |
| Swimmers at a surface | `URafCharacterMovementComponent::ImmersionDepth()` returns how much of the capsule is under the surface. The engine's swim physics then floats and bobs the swimmer. | The override exists from the start and returns 1. |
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

Air volumes aren't only for swimming. This table lists who is expected to ask, so the two questions can be checked against real uses. Only the first three rows are built by this plan.

| User | Asks | About which point | Runs where |
|---|---|---|---|
| Swimming (phase 2) | `IsInWater` | The capsule's center | Server and owning client, every move |
| Save: waiting for ground (phase 2) | `IsInWater` | The restored pawn's location | Server, once per restored player |
| Debug view (phase 1) | Both questions, and the list of volumes | Every character | Each machine, while the variable is on |
| Breath and oxygen | `IsInWater` for the head; `FindAirVolumeAt` for the air a player breathes | The eyes | Server, with the meter replicated on the player |
| Underwater look and sound (Biomes phase 3) | `IsInWater` | The camera | Local machine, every frame |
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
- **A character changing air volume** would get a small reporting component on the character, as `URafVehiclePassengerComponent` reports the vehicle. It isn't built now, since nothing needs it yet.

## Plan

Two phases, one pull request each. The code below is the intended shape, written against the 5.8 source. It has not been compiled.

### Before starting

1. Read `AGENTS.md`, your machine's file in `DevMachines/`, and the rules files of the systems this touches: Vehicles, World, Save, Interaction and Settings.
2. Work in your own worktree under `.claude/worktrees/`. Never switch branches in the main checkout.
3. The plan was read against the code at `82751b1`. Where a file it names has changed since, check the step against the code first.
4. Both phases add classes, so each needs the editor build with the editor closed. Ask the user to close the editor before building. If it must stay open, the compile check (building `Raf`) still proves the code compiles.

### What must stay the same

- Walking, jumping and riding inside the greybox vehicle and rooms, including on a moving vehicle, and all of `Lvl_ThirdPerson`.
- The vehicle's physics: the hull's mass and how it moves.
- Interaction traces, the camera and item drops, none of which may notice the air shapes.
- Existing saves load, and no reflected name is renamed or removed.
- No new replicated property, RPC or saved field in either phase.

### The code it builds on

- **No water or swimming code exists yet.**
- **`URafCharacterMovementComponent`** (`Source/Raf`) already overrides the engine's movement for riding: `SetBase`, `UpdateBasedMovement`, `GetImpartedMovementBaseVelocity`, `OnTeleported` and `SetPostLandedPhysics`. Swimming's hooks go beside them. `raf.Vehicles.Debug` is defined in its `.cpp`.
- **`ARafCharacter`** binds Enhanced Input actions to public `Do*` functions. `DoMove` uses the control rotation's yaw only. Its constructor sets the template's movement values.
- **Vehicles** have one simulated `Hull` (preset `VehicleHull`, which ignores pawns). Characters walk on query-only `VehiclePassenger` pieces attached to it. `ARafVehicle::FindVehicleOf(Component)` returns the vehicle a component is part of.
- **The two greybox rooms** are built in C++ constructors: `ARafGreyboxVehicle` and `ARafGreyboxRoom`, both 12 × 6 × 3.6 m inside, with 20 cm walls and a 2 m doorway in the -X wall. The vehicle's origin is the middle of the room. The room's origin is the underside of its 40 cm floor.
- **Saved state comes free for components.** A vehicle's `Save` component saves the `SaveGame` fields of its components, and the world generator saves a megastructure's by region. Both key them by component name.
- **`URafBiomeSubsystem`** is the model for a world subsystem with a debug view: a static `Get`, game and PIE worlds only, and a tick that draws while its variable is on. The world generator hands it data at `BeginPlay` on every machine.
- **Collision:** one custom channel so far, `Interaction` (`ECC_GameTraceChannel1`, default Block). A new preset must list a response to it, or it blocks interaction traces.
- **`URafSaveSubsystem::ApplyPlayer`** holds a restored player who isn't aboard a vehicle until a trace finds ground (`HoldUntilGround`). `HasGroundBelow` traces for object types WorldStatic and WorldDynamic.
- **`ARafWorldGenerator::Find`** iterates actors, so it's too slow to call per query. The generator's `BeginPlay` and `EndPlay` run on every machine.

### The engine it builds on (5.8)

| Fact | Where | Why it matters |
|---|---|---|
| `GetPhysicsVolume()` and `IsInWater()` are virtual. `APawn::GetPhysicsVolume()` forwards to the movement component. | `MovementComponent.h`, `Pawn.cpp` | Raf can tell the engine a character is in water without a placed volume. |
| Swimming reads `GetPhysicsVolume()->bWaterVolume` directly in `PhysSwimming`, `Swim` and `ImmersionDepth`. `SetDefaultMovementMode`, `SetPostLandedPhysics` and `OnTeleported` read `IsInWater()`. | `CharacterMovementComponent.cpp` | One override covers possession, landing, teleports and leaving the water. |
| `PhysSwimming` ends with: no water volume and still swimming, so switch to falling. | same | Leaving water needs no Raf code. |
| Swimming starts only from `PhysicsVolumeChanged`, which fires when the capsule overlaps a placed volume. | same | Nothing fires for Raf's water, so Raf starts swimming itself. |
| `UpdateCharacterStateBeforeMovement` is virtual and runs at the start of `PerformMovement` (server moves, the owning client's moves and its replays) and of `SimulateMovement` (other players' copies). | same, lines 2260 and 2874 | The place to start swimming inside the predicted move. |
| `ShouldRemainVertical()` is false while swimming, and `ComputeOrientToMovementRotation` turns the character toward its acceleration. | same, line 6606 | Acceleration straight up has no heading: the engine would turn the swimmer to face +X. Needs an override. |
| `ImmersionDepth()` is virtual. It traces the volume's brush to find a surface. | same, line 3807 | The hook for a water surface later. Overridden now so nothing depends on tracing a brush with no shape. |
| `ConstrainInputAcceleration` drops vertical input only while walking or falling. `CanAttemptJump` is false while swimming. | same | Vertical swim input works as plain movement input, and Jump's own binding can stay. |
| `OnMovementModeChanged` clears the movement base when a character starts swimming, and hands over the base's velocity only when it starts falling. | same, line 1407 | Swimming out of a moving vehicle keeps none of its speed (see Not done yet). |
| `UWorld::AddPhysicsVolume` skips subclasses of `ADefaultPhysicsVolume`, and World Settings takes a `TSubclassOf<ADefaultPhysicsVolume>`. | `World.cpp`, `WorldSettings.h` | A shapeless water volume derived from it costs nothing and is a supported subclass. |
| Object-type queries match on the shape's object type alone, whatever its responses. | `WorldCollision.cpp`, `CollisionQueryFilterCallback.cpp` | Air shapes can ignore every channel and still be found. It is also why they need an object type of their own: as WorldDynamic they would count as ground for `HasGroundBelow`. |

### Config

In `Config/DefaultEngine.ini`, under `[/Script/Engine.CollisionProfile]`: add the channel after the `Interaction` channel's line, and the preset after `ItemDrop`.

```ini
+DefaultChannelResponses=(Channel=ECC_GameTraceChannel2,DefaultResponse=ECR_Ignore,bTraceType=False,bStaticObject=False,Name="AirVolume")
+Profiles=(Name="AirVolume",CollisionEnabled=QueryOnly,bCanModify=True,ObjectTypeName="AirVolume",CustomResponses=((Channel="WorldStatic",Response=ECR_Ignore),(Channel="WorldDynamic",Response=ECR_Ignore),(Channel="Pawn",Response=ECR_Ignore),(Channel="Visibility",Response=ECR_Ignore),(Channel="Camera",Response=ECR_Ignore),(Channel="PhysicsBody",Response=ECR_Ignore),(Channel="Vehicle",Response=ECR_Ignore),(Channel="Destructible",Response=ECR_Ignore),(Channel="Interaction",Response=ECR_Ignore)),HelpMessage="Shape of a Raf Air Volume: the space inside holds air. Nothing collides with it or traces it. Only the water system's query finds it.")
```

### `URafAirVolumeComponent`

```cpp
/** Object channel of air volume shapes, "AirVolume" in Config/DefaultEngine.ini. Only URafWaterSubsystem queries it. */
inline constexpr ECollisionChannel RafObjectChannel_AirVolume = ECC_GameTraceChannel2;

UCLASS(ClassGroup=(Raf), meta=(BlueprintSpawnableComponent))
class URafAirVolumeComponent : public USceneComponent
{
	GENERATED_BODY()

public:

	/** Collision preset of its shapes */
	static const FName ShapeCollisionProfile;   // "AirVolume"

	/** Constructor */
	URafAirVolumeComponent();                   // never ticks

	/** Returns the air volume Shape belongs to: the nearest one above it in the attachment chain, or null */
	static URafAirVolumeComponent* FindVolumeOf(USceneComponent* Shape);

	/** Returns whether it holds air at Point, a place inside its shapes. Always true until volumes can flood. */
	bool HasAirAt(const FVector& Point) const;

	/** Fills OutShapes with its shapes: the primitives attached under it, at any depth, with the AirVolume preset */
	void GetShapes(TArray<UPrimitiveComponent*>& OutShapes) const;

protected:

	/** Every machine: joins the water subsystem, and warns when it has no shape or holds a primitive without the preset */
	virtual void BeginPlay() override;

	/** Every machine: leaves the water subsystem */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
```

- `GetShapes` walks `GetChildrenComponents(true, ...)` and keeps each `UPrimitiveComponent` whose `GetCollisionObjectType()` is `RafObjectChannel_AirVolume` and whose `IsQueryCollisionEnabled()` is true.
- `FindVolumeOf` walks `GetAttachParent()` upward from the shape and returns the first `URafAirVolumeComponent`.
- `BeginPlay` logs to `LogRaf` at Warning for a volume with no shapes ("... has no shape with the AirVolume preset under it, so it holds no air") and for each primitive under it that isn't a shape, then calls `RegisterAirVolume`. `EndPlay` calls `UnregisterAirVolume`.

### `URafWaterSubsystem`

Modelled on `URafBiomeSubsystem`: the same `Get`, `DoesSupportWorldType`, `Tick` and `GetStatId`, and the variable defined in the `.cpp` under `#if !UE_BUILD_SHIPPING`.

```cpp
UCLASS()
class URafWaterSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:

	/** Returns the water subsystem of WorldContext's world, or null */
	static URafWaterSubsystem* Get(const UObject* WorldContext);

	/** Returns whether Point is in water. The same rule on every machine. */
	UFUNCTION(BlueprintPure, Category="Water")
	bool IsInWater(const FVector& Point) const;

	/** Returns the air volume Point is inside, or null. Where volumes overlap, either. */
	UFUNCTION(BlueprintPure, Category="Water")
	URafAirVolumeComponent* FindAirVolumeAt(const FVector& Point) const;

	/** Every machine: sets whether everything outside air volumes is water. The world generator turns it on while it plays. */
	void SetWorldUnderwater(bool bUnderwater);

	/** Returns whether everything outside air volumes is water */
	bool IsWorldUnderwater() const { return bWorldUnderwater; }

	/** Called by an air volume when it begins play */
	void RegisterAirVolume(URafAirVolumeComponent& Volume);

	/** Called by an air volume when it ends play */
	void UnregisterAirVolume(URafAirVolumeComponent& Volume);

	/** Returns the air volumes in play on this machine */
	const TArray<TWeakObjectPtr<URafAirVolumeComponent>>& GetAirVolumes() const { return AirVolumes; }

	/** Phase 2. Returns the physics volume a character in water reports to the engine's movement, or null before play starts */
	APhysicsVolume* GetWaterPhysicsVolume() const;

	//~ Begin UTickableWorldSubsystem
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;   // phase 2: spawns the water physics volume
	virtual void Tick(float DeltaTime) override;               // draws raf.Water.Debug
	virtual TStatId GetStatId() const override;
	//~ End UTickableWorldSubsystem

protected:

	/** Only game and PIE worlds have water */
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:

	/** Fills OutVolumes with the air volumes whose shapes contain Point */
	void FindAirVolumesAt(const FVector& Point, TArray<URafAirVolumeComponent*, TInlineAllocator<4>>& OutVolumes) const;

	/** Draws the air volumes and each character's state for raf.Water.Debug */
	void DrawDebug() const;

	/** Air volumes in play */
	TArray<TWeakObjectPtr<URafAirVolumeComponent>> AirVolumes;

	/** Whether everything outside air volumes is water */
	bool bWorldUnderwater = false;

	/** Phase 2. The water the engine's movement sees. Spawned on each machine when play starts; not replicated or saved. */
	UPROPERTY(Transient)
	TObjectPtr<ARafWaterPhysicsVolume> WaterPhysicsVolume;
};
```

The two functions that carry the rule:

```cpp
bool URafWaterSubsystem::IsInWater(const FVector& Point) const
{
	TArray<URafAirVolumeComponent*, TInlineAllocator<4>> Volumes;
	FindAirVolumesAt(Point, Volumes);

	// outside every volume the world decides. Inside, the volumes do, and air wins where they overlap
	if (Volumes.IsEmpty())
	{
		return bWorldUnderwater;
	}
	for (const URafAirVolumeComponent* const Volume : Volumes)
	{
		if (Volume->HasAirAt(Point))
		{
			return false;
		}
	}
	return true;
}

void URafWaterSubsystem::FindAirVolumesAt(const FVector& Point, TArray<URafAirVolumeComponent*, TInlineAllocator<4>>& OutVolumes) const
{
	const UWorld* const World = GetWorld();
	if (!World)
	{
		return;
	}

	// an object query matches on the shape's object type alone, so the preset can ignore every channel
	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Point, FQuat::Identity, FCollisionObjectQueryParams(RafObjectChannel_AirVolume),
		FCollisionShape::MakeSphere(RafWater::PointRadius), FCollisionQueryParams(SCENE_QUERY_STAT(RafAirVolume), false));

	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (URafAirVolumeComponent* const Volume = URafAirVolumeComponent::FindVolumeOf(Overlap.GetComponent()))
		{
			OutVolumes.AddUnique(Volume);
		}
	}
}
```

- `RafWater::PointRadius` is a 1 cm constant in the `.cpp`'s namespace. `FOverlapResult` needs `Engine/OverlapResult.h`.
- `FindAirVolumeAt` returns the first entry of the same list, or null.
- `DrawDebug` draws each shape (`DrawDebugBox`, `DrawDebugSphere` or `DrawDebugCapsule` for the three collision components, the bounds for anything else) and a `DrawDebugString` label per volume and per character, the way `URafCharacterMovementComponent::DrawRidingDebug` does. Put the character's label 60 cm above the capsule, so it clears the `raf.Vehicles.Debug` label at 40.

### `ARafWaterPhysicsVolume` (phase 2)

```cpp
/** The physics volume a character in water reports to the engine: Water Volume on, and no shape. */
UCLASS(NotPlaceable, Transient)
class ARafWaterPhysicsVolume : public ADefaultPhysicsVolume
{
	GENERATED_BODY()

public:

	/** Constructor */
	ARafWaterPhysicsVolume();   // bWaterVolume = true;
};
```

`URafWaterSubsystem::OnWorldBeginPlay` spawns it with `InWorld.SpawnActor<ARafWaterPhysicsVolume>(SpawnParams)`, with `RF_Transient` in `SpawnParams.ObjectFlags`.

### `URafCharacterMovementComponent` (phase 2)

Four overrides, all public in the engine's class, and one private helper with its cache.

```cpp
bool URafCharacterMovementComponent::IsCenterInWater() const
{
	if (!UpdatedComponent)
	{
		return false;
	}

	// the engine asks for the physics volume many times in a move. The answer only changes with the place or the frame
	const FVector Center = UpdatedComponent->GetComponentLocation();
	if (WaterQueryFrame != GFrameCounter || WaterQueryLocation != Center)
	{
		const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this);
		bWaterQueryResult = Water && Water->IsInWater(Center);
		WaterQueryFrame = GFrameCounter;
		WaterQueryLocation = Center;
	}
	return bWaterQueryResult;
}

APhysicsVolume* URafCharacterMovementComponent::GetPhysicsVolume() const
{
	// physics volumes are level brushes, so a vehicle can't carry one. In water the engine gets one water volume with no
	// shape instead, and its own checks (possession, landing, teleports, leaving the water) follow from it
	if (IsCenterInWater())
	{
		const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this);
		if (APhysicsVolume* const WaterVolume = Water ? Water->GetWaterPhysicsVolume() : nullptr)
		{
			return WaterVolume;
		}
	}
	return Super::GetPhysicsVolume();
}

float URafCharacterMovementComponent::ImmersionDepth() const
{
	// water has no surface yet, so a swimmer is always fully under. A flooded volume's surface will count here
	return IsInWater() ? 1.0f : 0.0f;
}

void URafCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);

	// the engine starts swimming only when the capsule enters a placed water volume, and Raf's water has no shape. Inside
	// the move, so the server and the owning client switch on the same one. Simulated proxies take the replicated mode
	if (CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy && (IsMovingOnGround() || IsFalling()) && CanEverSwim() && IsInWater())
	{
		SetMovementMode(MOVE_Swimming);
	}
}

FRotator URafCharacterMovementComponent::ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const
{
	// a swimmer stays upright, and acceleration straight up or down has no heading: the engine would turn it to face +X
	if (IsSwimming() && Acceleration.SizeSquared() >= UE_KINDA_SMALL_NUMBER)
	{
		const FVector Level = ProjectToGravityFloor(Acceleration);
		return Level.SizeSquared() < UE_KINDA_SMALL_NUMBER ? CurrentRotation : Level.Rotation();
	}
	return Super::ComputeOrientToMovementRotation(CurrentRotation, DeltaTime, DeltaRotation);
}
```

The cache is three `mutable` members: `uint64 WaterQueryFrame = MAX_uint64`, `FVector WaterQueryLocation` and `bool bWaterQueryResult`. The start-of-move check never fires from `MOVE_None`, so a player the save system holds stays held.

### `ARafCharacter` (phase 2)

```cpp
// constructor, beside the other movement values: a swimmer who lets go stops within about a meter
GetCharacterMovement()->BrakingDecelerationSwimming = 400.0f;

// SetupPlayerInputComponent: Triggered fires every frame the key is held, and on foot DoSwimVertical does nothing
EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Triggered, this, &ARafCharacter::SwimUp);
EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Triggered, this, &ARafCharacter::SwimDown);

void ARafCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// swimmers go where the camera looks, up and down included. On foot, forward stays level
		const bool bSwimming = GetCharacterMovement()->IsSwimming();
		const FVector ForwardDirection = FRotationMatrix(bSwimming ? FRotator(Rotation.Pitch, Rotation.Yaw, 0) : YawRotation).GetUnitAxis(EAxis::X);

		// sideways stays level either way
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void ARafCharacter::DoSwimVertical(float Up)
{
	// only swimmers move this way
	if (GetCharacterMovement()->IsSwimming())
	{
		AddMovementInput(FVector::UpVector, Up);
	}
}
```

- `CrouchAction` is a new `UPROPERTY(EditAnywhere, Category="Input") UInputAction*` beside `JumpAction`.
- `SwimUp` and `SwimDown` are protected handlers that call `DoSwimVertical(1.0f)` and `DoSwimVertical(-1.0f)`.
- `DoSwimVertical` is a public `UFUNCTION(BlueprintCallable, Category="Input")`, like the other `Do*` functions.
- Jump's `Started` and `Completed` bindings stay as they are.

### Smaller changes

```cpp
// ARafWorldGenerator::BeginPlay, before StartGenerating(). EndPlay passes false, beside the biome subsystem's reset
if (URafWaterSubsystem* const Water = URafWaterSubsystem::Get(this))
{
	// everything outside air volumes is water, on every machine
	Water->SetWorldUnderwater(true);
}

// ARafGreyboxVehicle's constructor. ARafGreyboxRoom's is the same with Root and FVector(0, 0, MiddleZ) as the box's location
AirVolume = CreateDefaultSubobject<URafAirVolumeComponent>(TEXT("AirVolume"));
AirVolume->SetupAttachment(HullBox);

// out to the outside of the walls, so the doorway is the water's edge; from the floor's top to the roof's underside
AirVolumeBox = CreateDefaultSubobject<UBoxComponent>(TEXT("AirVolumeBox"));
AirVolumeBox->SetupAttachment(AirVolume);
AirVolumeBox->InitBoxExtent(FVector(OuterLength, OuterWidth, Height) * 0.5f);
AirVolumeBox->SetCollisionProfileName(URafAirVolumeComponent::ShapeCollisionProfile);
AirVolumeBox->SetGenerateOverlapEvents(false);
AirVolumeBox->SetCanEverAffectNavigation(false);

// URafSaveSubsystem::ApplyPlayer: in water they float, so there's no ground to wait for
if (!Vehicle)
{
	const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(Pawn);
	if (!Water || !Water->IsInWater(Pawn->GetActorLocation()))
	{
		HoldUntilGround(*Pawn, FVector::ZeroVector, FVector::ZeroVector);
	}
}
```

Both greybox classes declare `AirVolume` and `AirVolumeBox` as `VisibleAnywhere` component properties, like `InteriorLight`.

### Phase 1: Water base

A check that needs the editor waits for the build at the end of its phase.

| Step | Do | Check |
|---|---|---|
| 1.1 | Add `"Raf/Water"` to `PublicIncludePaths` in `Raf.Build.cs`. | |
| 1.2 | Add the `AirVolume` channel and preset to `Config/DefaultEngine.ini` (Config, above). | After the editor restarts, Project Settings > Collision lists the object channel and the preset. |
| 1.3 | Write `URafAirVolumeComponent`. | It appears in the Components panel as Raf Air Volume. |
| 1.4 | Write `URafWaterSubsystem` without the phase 2 parts: `Get`, the two questions, `SetWorldUnderwater`, the register functions, the list, and `raf.Water.Debug` with its drawing. | |
| 1.5 | In `ARafWorldGenerator`, mark the world underwater in `BeginPlay` and clear it in `EndPlay`. | |
| 1.6 | Add `AirVolume` and `AirVolumeBox` to `ARafGreyboxVehicle` and `ARafGreyboxRoom`. | In the editor, `BP_GreyboxVehicle` shows both components with the box around the room. |
| 1.7 | Docs: the phase 1 rows of the docs table under Files. | |
| 1.8 | Build `RafEditor` with the editor closed. | The build passes with no new warnings. |
| 1.9 | Hand the phase 1 test (Testing) to the user, then read `LogRaf`. | The test passes, and the log has no warning from an air volume. |

### Phase 2: Swimming

| Step | Do | Check |
|---|---|---|
| 2.1 | Write `ARafWaterPhysicsVolume`. Add `OnWorldBeginPlay`, `GetWaterPhysicsVolume` and the `WaterPhysicsVolume` property to the subsystem. | |
| 2.2 | Add the four overrides and the cached query to `URafCharacterMovementComponent`. Update its class comment: it now does riding and swimming. | |
| 2.3 | In `ARafCharacter`: `CrouchAction`, the two `Triggered` bindings, `SwimUp`, `SwimDown`, `DoSwimVertical`, the new `DoMove`, and Braking Deceleration Swimming in the constructor. | |
| 2.4 | In `URafSaveSubsystem::ApplyPlayer`, skip `HoldUntilGround` for a player in water. | |
| 2.5 | In `World/RafWorldDebug.cpp`, change `raf.World.GoToMegastructure`'s help: it says the command or noclip is how players get into a room, and they can now swim to one. | |
| 2.6 | Build `RafEditor` with the editor closed. | The build passes. |
| 2.7 | Ask the user to open the editor on the branch that gets the asset edits. Through Unreal MCP, read first: `IA_Jump`'s triggers and `BP_ThirdPersonCharacter`'s movement overrides (Files has what both must show). Then list the four asset changes, ask the user to save, and make them. | Each MCP call reports success. The settings screen's Controls tab lists Crouch after Jump. |
| 2.8 | Docs: the phase 2 rows of the docs table under Files. | |
| 2.9 | Hand the phase 2 test (Testing) to the user, then read `LogRaf`. | The test passes for the host and a client. |

### If a check fails

| Symptom | Likely cause | What to do |
|---|---|---|
| The debug view draws the box, but every label says water. | The overlap query finds no shapes. | Confirm the box's preset is `AirVolume` and its collision is Query Only at runtime. If both hold, the object query isn't matching. Switch to a query by channel, and say so: give the preset an Overlap response to its own `AirVolume` channel, and ask with `OverlapMultiByChannel` on `RafObjectChannel_AirVolume`. Change nothing else in the preset. |
| Link errors about `ADefaultPhysicsVolume`. | The class is `MinimalAPI`. | Derive `ARafWaterPhysicsVolume` from `APhysicsVolume` instead. It then counts as a placed volume, which costs a little per move and changes nothing else, since it has no shape to overlap. |
| Holding Jump moves a swimmer up for one frame only. | `IA_Jump` or its mapping has a Pressed trigger. | Report it. Don't change `IA_Jump`'s triggers without asking: the key is rebindable and already saved in players' settings. |
| A swimmer turns to face one direction when moving straight up or down. | The `ComputeOrientToMovementRotation` override isn't reached. | Check Orient Rotation To Movement is still on and the override's signature matches the engine's. |
| A swimmer slowly sinks or rises when idle. | Buoyancy isn't 1 on the Blueprint, or `ImmersionDepth` isn't returning 1. | Read `BP_ThirdPersonCharacter`'s movement overrides. |
| The character flickers between swimming and falling at a doorway. | It is crossing the boundary every move. | Report it with the steps. The fix would be a margin in `IsCenterInWater`, which is a behavior choice. |
| Corrections every frame while swimming on a client. | The server and the client disagree about water. | Compare both windows with `raf.Water.Debug 1`. Away from a moving vehicle they must agree. |

### What not to do

- Don't add a water level, replication or `SaveGame` fields to the volume. That is flooding.
- Don't make the preset respond to any channel, apart from the fallback in the table above, and don't give the shapes overlap events.
- Don't put water logic in `ARafCharacter` beyond the input functions.
- Don't query the `AirVolume` channel from anywhere but the subsystem.

## Testing

There are no automated tests, so the user verifies in PIE. Both tests run in `Lvl_WorldGenTest` with Net Mode "Play As Listen Server" and 2 players unless a step says otherwise. Turn Editor Preferences > General > Raf Save > Save In PIE off, so each run starts fresh, except where a step turns it on. After each test, read `LogRaf` before asking what the user saw.

### Phase 1: air volumes

1. Run `raf.Debug.ExecOn 0 raf.Water.Debug 1` and `raf.Debug.ExecOn 1 raf.Water.Debug 1`. Both windows draw the same box around the greybox's room, and every character's label reads air with the volume's name.
2. The client walks out through the open back door. In both windows its label turns to water as its center passes the outside of the wall. It falls, as before this change.
3. The host runs `raf.World.GoToMegastructure`. Its label reads air inside the room, and the room's box is drawn in both windows.
4. Inside the greybox, Interact still closes and opens the door, and the camera doesn't pull in.
5. With `raf.VehicleParts.Debug 1`, the hull's mass is what it was before the change.
6. In `Lvl_ThirdPerson`, every label reads air: with the volume's name inside the greybox, and without one outside.
7. `LogRaf` has no warning from an air volume.

### Phase 2: swimming

First check, through Unreal MCP, that `BP_ThirdPersonCharacter`'s movement component doesn't override Braking Deceleration Swimming, Buoyancy, Can Swim, Max Swim Speed or Rotation Rate.

| Step | Do | The host and the client should see |
|---|---|---|
| 1 | Both players spawn inside the greybox. Each walks out through the open back door. | They walk inside and swim outside. Letting go, they stop within about a meter and hang still. Holding forward moves them where the camera looks, up and down included, and strafing stays level. Each window shows the other player the same way. |
| 2 | Hold Jump, then Crouch (C), without moving otherwise. | Jump moves the swimmer straight up and Crouch straight down. The character stays upright and keeps facing the way it faced. |
| 3 | Swim back in through the door. | The player drops to the floor and walks. With `raf.Water.Debug 1`, both windows draw the same volume and agree on each character. |
| 4 | The host swims outside the back door while the client leaves and joins again. | The client sees the host swimming. |
| 5 | Start the greybox's engines. Run `NetEmulation.PktLag 50` and `p.NetShowCorrections 1` in each window. Walk around inside while it moves, then walk the client out through the back door. | Everyone keeps walking inside, and jumping lands without a lurch. The client swims and is left behind, with at most a correction at the doorway, and the host sees it swim. |
| 6 | The host runs `raf.World.GoToMegastructure`, opens the door, walks out, and swims back in. | Walking inside the room, swimming outside, and walking again inside. |
| 7 | Turn Save In PIE on. Swim out of the greybox, stop, and end play. Play again. | The player is back where they were and swims at once. The log has no `waits for the terrain under it` line for them. |
| 8 | Open `Lvl_ThirdPerson`. | Everything walks as before, and Crouch does nothing. |
| 9 | Open the settings screen's Controls tab. Rebind Crouch, apply, and swim. | Crouch (C) is listed after Jump. The new key moves a swimmer down, and C no longer does. |

### What the tests don't cover

- **Steam and packaged builds.** Single-process PIE is the gameplay test here, as for the other systems.
- **Many swimmers.** The cost of the water query is estimated, not measured (see How sure this is).

## How sure this is

- **Read, not run.** The plan was checked against the repository at `82751b1` and the installed 5.8 engine source. Nothing was compiled or played. Phase 1's debug view is the first real proof, which is why it comes first and changes nothing else.
- **The engine hooks were read line by line:** the virtual functions, where the engine reads the water flag, how swimming starts and stops, and how the default physics volume is treated. The engine it builds on, under Plan, lists them.
- **One thing was read only in part.** Object-type queries are documented in the engine's own code as matching on object type alone, and the repository's ground check already relies on that. The filter itself lives in the Chaos module, which wasn't read. Step 1 of the phase 1 test settles it, and If a check fails has the fallback: a query by channel.

### Risks

| Risk | Effect | How it is handled |
|---|---|---|
| A subclass of `ADefaultPhysicsVolume` doesn't link from the game module. | Phase 2 fails to build. | Derive from `APhysicsVolume` instead (If a check fails). Behavior is the same. |
| The server and a client place a moving vehicle slightly differently. | A correction when a client crosses the doorway of a moving vehicle. | Accepted, and already true for boarding and leaving. Inside, a character's center stays at least 60 cm from the box's faces, so walking aboard never flips. |
| The water query's cost with many characters. | One scene query per character, per frame and position. Fine for players by estimate, not measured. | Measure once creatures use this movement component. The cache is the place to coarsen it. |
| A joining client can have its own character a moment before the vehicle or room around it is in place. | Until that arrives, the client has no air volume there, so it predicts swimming and the server corrects it. | Accepted. The client has no floor there in that moment either, as today. |
| A vehicle moves after a character asked about water in the same frame. | The answer is one frame old. | Accepted. |
| The host's pawn is possessed before play starts, when the water physics volume doesn't exist yet. | It starts walking or falling. | The first move starts it swimming. |
| A moving vehicle meets a swimmer outside it. | Not tested. The hull ignores pawns, so the vehicle is expected to pass over the swimmer, whose own movement then pushes it out of the walls. | The user's call: nothing for now outside a moving submarine. |
| `IA_Jump`'s `Triggered` event doesn't fire every frame. | Swimming up works for one frame per press. | Step 2.7 reads the asset first. |

### Open questions

None of these block either phase.
- **The name Water** for the system, and `raf.Water.Debug`. It costs nothing to change before code exists. Later, a rename touches the folder, the class names, the docs and one console variable, but no saves.
- **Swim speed.** Max Swim Speed stays at the engine's 300 cm/s against 500 on foot. It is a property, for the user to tune after the first playtest.
- **Crouch on foot** does nothing yet.
- **For the flooding design, later:** what an open door to the sea does to a dry room, openings in the floor, how the water surface behaves in a tilted vehicle, and whether swimmers face the way they swim once there are swim animations.

### What a later change would cost

| Change | Cost |
|---|---|
| A different point than the capsule's center decides swimming | One function, `IsCenterInWater`. |
| A sea surface in some level | The second step of the rule, inside `IsInWater`. |
| Volumes that aren't on vehicles or structures | None: any actor can hold the component. |
| Renaming a volume's component after flooding ships | Its saved water level is lost, as with any saved component. Before flooding, renames are free. |

## Not done yet

- **Flooding** (the user's call: later). Nothing floods yet, and Flooding says where it will go.
- **Airlocks** that fill with water when opened (the user's call). Until then, a doorway is the water's edge.
- **Leaving a moving vehicle into water** keeps none of its speed, since starting to swim always ends riding (the Vehicles README's "Swimming out of a moving vehicle").
- **A moving vehicle and swimmers outside it.** The hull ignores pawns, so a moving vehicle is expected to pass over a swimmer, whose own movement then pushes it out of the walls. This isn't tested. Nothing for now outside a moving submarine (the user's call).
- **Swim animations.** Swimmers use the walking animations.
- **Crouch on foot** does nothing yet.
- **A sea surface** (the user's call: players can't reach it).
- **Breath and oxygen, the underwater look and sound, floating drops and the other later users** in Other users of air volumes.
