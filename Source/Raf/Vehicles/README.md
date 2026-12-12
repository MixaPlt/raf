# Vehicles

Physics-driven vehicles that characters can ride inside or on top of. Example: a submarine that falls and hits walls while players walk around inside it. Vehicles are Raf's core gameplay system.

## Files

| File | What it is |
|---|---|
| `RafVehicle` | Abstract base actor: a simulated `Hull` (the root, a static mesh whose simple collision is the physics shape), `Parts`, which runs the vehicle's parts such as thrusters (`Source/Raf/VehicleParts/README.md`), and `Save`, which saves it with the world (see "Saving"). Sets up how the hull replicates (see "Networking"), and lets its riders go if it's destroyed during play (see "Riding"). Subclass it in Blueprint to make a vehicle. |
| `RafVehiclePassengerComponent` | Lives on characters (already on `ARafCharacter`). Tells gameplay which vehicle the character rides: `GetVehicle` and `OnVehicleChanged`. |
| `Source/Raf/RafCharacterMovementComponent` | Not in this folder: Raf's character movement, which makes characters ride vehicles (see "Riding"). `ARafCharacter` uses it. |
| `RafVehicleSeatComponent` | A seat or helm: an interactable one character takes and leaves with Interact. With a `Control Id` its outputs follow the occupant's movement keys (see "Seats"). |
| `RafVehicleSeatUserComponent` | Lives on characters (already on `ARafCharacter`). Holds the replicated seat the character is in, and sends the owning player's input to the server while seated. |
| `ABP_Unarmed` (`Content/Characters/Mannequins/Anims/Unarmed`) | Not in this folder: plays the sitting clip and fits it to the seat (see "Sitting pose"). |
| `MM_Sit_Idle` (`Content/Characters/Mannequins/Anims/Sit`) | The sitting clip, retargeted from Mixamo's Sitting Idle. |
| `MM_Hand_Grip`, `MM_Hand_Flat` (same folder) | One-frame finger poses for both hands: a fist around a stick, and an open hand. |
| `RafVehicleUprightComponent` | Tips the vehicle back upright, like buoyancy would, with a torque of `Strength` per radian of tilt. Runs on every machine. Vehicles opt in. |
| `RafVehicleTestMotionComponent` | Debug driver: pushes the vehicle back and forth and swings its yaw, with optional delayed gravity. Runs only on the server. |
| `RafTestVehicle` | Test vehicle: a floating room built from engine cubes, with a sliding door at the back, a ceiling light, an air volume (`Source/Raf/Water`), an upright component and a test motion component. The door is the interaction system's test interactable: players open and close it with Interact. A shelf in the front left corner has the test ladder (`Source/Raf/Climbing`), and a console on the front wall the test helm (`Helm`, see "Seats"). Its hull is a box (`UBoxComponent`) swapped in from C++, with gravity off and water-like drag, the test motion drifts it back and forth, and the upright component keeps it level. `BP_TestVehicle` (`Content/Vehicles`) is the one to place, and the current prototype of the submarine: it mounts four `BP_Thruster` attachments, two pushing forward and two vertical, each with its own switch, and a `BP_DuctedThruster` outside each side wall, links the helm to its engines, and turns the test motion's drifting off. |

## How it works

### Two kinds of collision

The collision presets are defined in `Config/DefaultEngine.ini`:

| Preset | Used for | Behavior |
|---|---|---|
| `VehicleHull` | The hull and any extra hull shapes | Query and physics, object type Vehicle. Collides with the world, physics objects and other vehicles. Ignores characters, Visibility, Camera and Interaction, so characters never touch it and can't push the vehicle. |
| `VehiclePassenger` | Everything characters walk on: floors, walls, decks, outer surfaces | Query only, object type WorldDynamic. Blocks characters and traces, and never affects the vehicle's physics. |

Rules:
- **The hull uses simple collision only.** Any static mesh works, as long as its simple collision (boxes, spheres, capsules, convex hulls) outlines the vehicle. A mesh set to "Use Complex Collision As Simple" can't simulate. `RafVehicle` logs a warning at play start if the hull has no usable simple collision.
- **The hull sleeps late:** its Sleep Family is Sensitive. At the default threshold a slowly turning hull falls asleep and loses its velocity, so self-righting only creeps.
- **C++ subclasses can change the hull's type.** It's a `UStaticMeshComponent` by default. Pass another primitive class (box, sphere, capsule) to `ObjectInitializer.SetDefaultSubobjectClass<T>(ARafVehicle::HullComponentName)` in the subclass constructor, as `RafTestVehicle` does. Blueprints can't change it. Because the type can change, `GetHull()` returns a `UPrimitiveComponent*`.
- **Query-only children follow the hull without being welded into its body.** That's why passenger collision can use complex (per-polygon) collision without changing the vehicle's mass or physics.
- **Children with physics collision are welded into the hull body.** Give extra hull shapes the `VehicleHull` preset. Everything else should be `VehiclePassenger`, `AirVolume` (an air volume's shapes) or `NoCollision`, otherwise characters push the vehicle around. `RafVehicle` logs a warning at play start for any such component.
- **Welding only passes up through primitives.** Every component between a hull shape and the hull must be another hull shape or a primitive with no collision. A scene component or a passenger mesh in between stops the weld, and the shape then adds nothing to the vehicle's shape or mass. `RafVehicle` logs a warning at play start for hull shapes that didn't weld.
- **Nothing aboard generates overlap events.** At play start the vehicle and its attachments turn them off on every component, whatever the Blueprint says: otherwise each one runs overlap queries every frame the vehicle moves, on every machine. Air volumes are found by object queries and interactables by traces, so neither needs them.
- **The vehicle never affects the navmesh.** `OnConstruction` turns off "Can Ever Affect Navigation" on all its components, and attachments do the same for theirs.

### Riding

A character rides a vehicle while its movement base is part of it: anything with the vehicle's passenger collision, such as a deck, a wall or the roof, including the meshes of attachments mounted on it. A climber is based on what its ladder is attached to, so a vehicle's ladder carries it too (`Source/Raf/Climbing`). In water a character swims instead, and starting to swim ends riding: in a level with a world generator, that's everywhere outside the vehicle's air volumes, the roof included (`Source/Raf/Water/README.md`). A character based on a crewmate, such as one landing on a crewmate's head, counts as riding the crewmate's vehicle; characters still slide off each other's heads, as the engine makes them. Standing next to the hull doesn't count.

`URafCharacterMovementComponent` (`Source/Raf/RafCharacterMovementComponent`, the movement component of `ARafCharacter`) does the riding:
- **Based on the hull.** Any base that's part of a vehicle becomes the vehicle's simulated hull. A rider who leaves mid-air takes both its linear and angular velocity, every machine names the same base, and walking from one deck to another isn't a base change.
- **Stays based in the air.** While riding, a character that jumps or falls keeps the base (`bStayBasedInAir`), so a jump lands on the same spot of a moving floor. It's let go, with the vehicle's velocity at its feet, once the first thing within the vehicle's `PassengerStayBasedInAirHeight` below it isn't part of its base: nothing, ground off the vehicle, or a crewmate. So dropping onto or past a crewmate ends riding until the character lands, and so does sliding off a crewmate's head, even over the deck (see "Not done yet"). The character's own Stay Based In Air settings apply whenever it rides nothing.
- **Landing carries velocity across.** Velocity on a moving base is relative to it. When a landing involves a vehicle, velocity is converted from the old base's frame into the new one. A character that jumped off a moving vehicle doesn't lurch forward when it lands back on it. One that lands on a moving vehicle from outside keeps its momentum, so it slides back briefly until friction catches it up: about 9 cm at 3 m/s with the default braking. A teleport keeps the velocity the character had.
- **Attachments don't snag riders.** While a rider follows a turning vehicle, the engine ignores the vehicle's own collision. `ARafCharacter::IsBasedOnActor` makes it ignore the attachments mounted on it too. Walking into them still collides as usual. The engine's own `bBasedMovementIgnorePhysicsBase` does nothing here in 5.8: it casts the base's attachment root to an actor, but a component's attachment root is a component.

Riding follows the movement base, and predicted movement already carries the base in every move, correction and replicated update. So the owning client and the server switch on the same move, and simulated proxies follow the base the server replicates. Nothing about riding replicates beyond the characters' own movement base: every machine works riding out from it. `ARafCharacter::BaseChange` applies the riding settings for every role. Riding can also end without the base changing, when the crewmate under a character stops riding: moves notice that, and let a falling character go with the crewmate's velocity, as the engine would have. A check once a frame catches anything else, such as a base that died.

`URafVehiclePassengerComponent` reports the vehicle to gameplay and the world save: `GetVehicle()` works it out on demand, and `OnVehicleChanged` fires once, at the end of the frame the vehicle changed in, with a `LogRaf` line on every machine.

**A vehicle that goes away lets its riders go.** When a vehicle is destroyed while the world keeps running, `ARafVehicle::EndPlay` lets every character based on it go with the vehicle's velocity, walking riders too, on every machine and for every role. When its level streams out, it does the same as removal begins (`FWorldDelegates::PreLevelRemovedFromWorld`), because by its EndPlay the hull is unregistered and has no velocity left to hand over. It also turns off its own and its attachments' collision then, so nobody lands back on it while its components unregister over the next frames. Nothing else would: the engine ignores a base that's gone, so riders would keep riding settings and the server would keep telling clients about a base they can't find. `ARafCharacter::PreReplication` also sends a base that's gone as none, so clients keep simulating the character. Teardown (stopping PIE, leaving, travel) keeps riders based, so the closing save still stores them relative to the vehicle. Don't destroy a vehicle from inside a rider's movement callbacks, such as hit or overlap events; defer it to the next tick.

Character movement already follows physics-simulated bases after the physics step, in the movement component's own post-physics tick, so don't move character ticks to `TG_PostPhysics`.

### Seats

A Raf Vehicle Seat (`URafVehicleSeatComponent`) is a place one character takes with Interact and leaves with Interact (the user's call). The character stays the player's pawn, so the HUD, inventory and save carry on as before. Epic's vehicles are possessed instead, which fits one driver per pawn, not a crew walking around inside.

- **Helm or plain seat.** With a `Control Id` (`Helm`) the seat is a remote control (`IRafVehicleControl`) with the outputs `Forward`, `Right` and `Up`, each -1 to 1. The vehicle's links decide what they drive, so every vehicle maps them its own way (`Source/Raf/VehicleParts/README.md`). Without a `Control Id` it's a plain seat.
- **Controls (the user's call):** while seated, Move forward and back is `Forward`, left and right is `Right`, and Jump and Crouch are `Up`, held, not sticky. `ARafCharacter::DoMove` and `DoSwimVertical` route them, so no new input actions or mapping contexts. The camera stays as it is. Nothing arrives while a menu blocks the pawn's input, which reads as zero.
- **Sitting is a movement mode,** `ERafCustomMovementMode::Seated`: each move takes the character to the seat at `SeatMoveSpeed` and holds it there, facing the seat's X, based on the hull. So it keeps riding, and nothing is attached. With a `Sit Height` the character sits (see "Sitting pose"); without one it's a standing place and plays idle.
- **Standing up:** the occupant's interaction focus stays on its seat, with the prompt "stand up", whatever it looks at. The move that stands up puts the character at the seat's `Exit Offset`, clear of a chair's collision, and falls from there, which lands on the floor at once.

| Where | What happens |
|---|---|
| Server | `Interact` on the seat calls `URafVehicleSeatUserComponent::SetSeat`, which sets the seat's `Occupant` and the character's `Seat`, both replicated. It frees the seat when the occupant leaves the game, stops being controlled (noclip) or the seat goes away. `ServerSetSeatInput` sets the seat's outputs, which the links read. |
| Owning client | Gathers the routed input each frame and sends it, in steps of 0.1, in a reliable RPC when it changes. Its moves enter and leave `Seated` from the replicated seat. |
| Every machine | Simulated proxies get the mode, base and position through the character's replication, so a late joiner sees a seated character at its seat. The animation Blueprint reads the mode and the replicated seat each update, so the pose needs nothing more. |

Sitting isn't predicted, so a client sits down about one round trip after the press.

### Sitting pose

One clip, fitted to each seat by IK, so seats of different shapes need no clips of their own. `ABP_Unarmed` plays `MM_Sit_Idle` while the character is `Seated` in a seat with a `Sit Height`:
- **`UpdateSeated`,** called after `UpdateClimbing`, reads the seat from the character's seat user component and sets what the pose needs, in the mesh's component space.
- **Pelvis:** a Transform (Modify) Bone moves it by `Sit Height` minus `SitClipSeatHeight`, the height of the seat the clip sits on, so the hips rest on the seat's top. The seat component is on the floor under the hips.
- **Feet:** a Two Bone IK per leg keeps each foot where the clip has it, on the floor (`SitClipFootLeft`, `SitClipFootRight`), or puts it at the seat's `LeftFoot` or `RightFoot` target.
- **Hands:** a Two Bone IK per arm puts a hand at the seat's `LeftHand` or `RightHand` target, and a Transform Bone turns it to the target's rotation; without a target the hand stays on the thigh, as in the clip.
- **Targets** are Scene components attached to the seat with that component tag. They mark where the bone goes: the wrist or the ankle. A hand target's X points from the wrist to the knuckles and its Z out of the back of the hand (`Sit Hand Left Offset` and `Sit Hand Right Offset` in `ABP_Unarmed` turn that into the bone's axes). A second tag on a hand target picks its finger pose, `Grip` or `Flat` (`PoseTargetHasTag`); `ABP_Unarmed` blends that clip onto the hand's finger bones only. Without one the fingers keep the clip's loose curl. Knees and elbows keep the clip's direction and feet its rotation.
- **Branch:** a Blend Poses by bool on `IsSitting` after the climb one, before the montage slot, blends in 0.2 s each way while the character moves to the seat. Foot IK stays off, as in every custom movement mode.

The clip is Mixamo's Sitting Idle (Y Bot, FBX, 30 fps, With Skin), 4.3 s, retargeted to `SKM_Quinn_Simple` like the climb clip, with the retargeter's Root Motion op off. The Mixamo sources aren't kept. `SitClipSeatHeight` (44 cm) and the feet were measured from the clip on `SKM_Quinn_Simple`, so a new clip or mesh needs them measured again.

### Networking

The hull simulates on every machine, and the server's physics state (location, rotation and velocities) replicates to clients. `RafVehicle` sets up three things that keep clients' hulls smooth:
- **Predictive Interpolation,** the actor's Physics Replication Mode.
  - A client moves the last state it received forward at that state's velocity and steers its hull towards it. It blends the velocities over about one update interval and eases out the remaining offset over at least 0.1 s plus the round trip.
  - It leaves the hull alone within 1 cm and 1.5° of the received state, and snaps it only when the hull gets stuck.
  - Clients see their vehicle about one one-way latency behind the server's.
- **The vehicle's own forces run on every machine.** Parts push each machine's copy of the hull from their replicated state (`Source/Raf/VehicleParts/README.md`), and so does the upright component's torque. Between updates, a client's hull moves as the server's does, so there's little to correct. Forces that only the server applies, like the test motion's drift and delayed gravity, reach clients only through correction, a little late.
- **Finer replicated movement.** Rotation replicates as 16-bit components, and location and velocities to one decimal. The engine's defaults step rotation by 1.4°, which is about 12 cm at 5 m from the center, and round angular velocity to whole degrees per second.

**A joining client** loads the vehicle where the level places it. The server sends the hull's state to every new connection, moving or asleep, and the client steers its hull there within about a second. That's also how a world loaded from a save reaches clients.

**`p.Resim.RewindBeforeAdvance=0`** (`[ConsoleVariables]` in `Config/DefaultEngine.ini`) is required while Physics Prediction is off. With 5.8's default of 1, clients take in received states only in the rewind callback, which Physics Prediction creates. Without it they never apply them: hulls agree only as far as the forces every machine runs, and a joining client keeps the vehicle at its level-placed transform.

Epic recommends one replication mode for all physics objects that interact; item drops still use Default. Physics Prediction (Project Settings) and async physics are off, though Epic recommends them for the best Predictive Interpolation results.

**Riders under latency.** The server checks a rider's position relative to the hull, so a client's hull lagging the server's costs nothing while riding. Boarding or leaving a moving vehicle is the exception: positions switch between world and hull space, the client's copy of the hull is about one round trip of movement away from the server's, and the server corrects the client by about hull speed × round trip (30 cm at 3 m/s and 100 ms). Only that client sees it, on its own character. PIE without network emulation has no lag and hides it.

### Saving

Every vehicle has a Raf Save component, `Save`, so the world save (`Source/Raf/Save`) keeps:
- the hull's transform and its linear and angular velocity, so a swimming vehicle carries on after a load
- the SaveGame state of its components and attachments: the parts' on/off state, health and thrust, the links, and toggles such as the test vehicle's door

Players riding a vehicle are saved relative to it, so a player who returns after it flew on comes back on its deck. One saved mid-jump in air is based on the vehicle again when restored, if its floor is below them, so they land on their spot while it moves. Nothing about saving runs on clients: the restored hull reaches them through physics replication.

## Making a vehicle

1. Create a Blueprint subclass of `RafVehicle`.
2. Assign `Hull` a mesh whose simple collision outlines the vehicle. Set it up in the Static Mesh editor (for example, Collision → Auto Convex Collision) or import `UCX_` shapes. If the mesh is only a collision proxy, untick **Visible**. Set mass, damping and gravity in its Physics section. To extend the shape, attach primitives with the `VehicleHull` preset to `Hull` or to another hull shape.
   For art that uses complex collision as simple, duplicate the mesh, set the copy's Collision Complexity back to the project default, generate convex collision, and use the copy as a hidden hull.
3. Add visual meshes under `Hull` and set them to **Movable**. Meshes characters should collide with get `VehiclePassenger`; the rest get `NoCollision`. Meshes set to "Use Complex Collision As Simple" work well as passenger collision but can't be the physics hull. To leave small details out of that collision, set the mesh's **Complex Collision Mesh** to a copy without them. Characters ride anything they stand on where there's air, so riding needs nothing else.
4. Give each segment a **Raf Air Volume** under `Hull`, with a Box Collision under it that fills the inside, set to the `AirVolume` preset (`Source/Raf/Water/README.md`). In a level with a world generator, a segment without one is full of water.
5. For a helm, add a mesh or `InteractionVolume` box players aim at, and under it a **Raf Vehicle Seat** where the character's feet go, X the way it faces. Set its **Control Id**, and add links from it in the vehicle's `Parts` component. For a chair, put the seat on the floor under where the hips go, set **Sit Height** to the height of the chair's top and **Exit Offset** to a spot beside it, and attach a Scene component with the component tag `LeftHand`, `RightHand`, `LeftFoot` or `RightFoot` under the seat wherever a hand or foot should go (see "Seats").
6. To move it, mount attachments such as `BP_Thruster` with Child Actor components (`Source/Raf/VehicleParts/README.md`). For a quick test without attachments, add the **Raf Vehicle Test Motion** component.

### The research submarine

`BP_ResearchSub` (`Content/Vehicles`) is the first real vehicle, a two-person sub built this way from `SourceArt/Vehicles/ResearchSub/SM_ResearchSub.blend`, with its meshes and materials in `Content/Vehicles/ResearchSub/`:

```
BP_ResearchSub (ARafVehicle)
├─ Hull              SM_ResearchSub_Hull: 5 convex hulls, Visible off; mass and damping as BP_TestVehicle's
│  ├─ Shell          SM_ResearchSub: hull, frame, hatch collar and details, VehiclePassenger, complex collision used as simple from SM_ResearchSub_Collision
│  ├─ Window         SM_ResearchSub_Window: the glass dome, VehiclePassenger, its own convex hull so it can come off later
│  ├─ LampLeft       SM_ResearchSub_Lamp: projector on the frame's lower left, NoCollision
│  │  └─ LampLeftLight  Spot Light along the lamp's +X: 6000 lm, 30 m, 12°/28° cone
│  ├─ LampRight      the same lamp mirrored on the lower right
│  │  └─ LampRightLight
│  ├─ Ladder         SM_ResearchSub_Ladder: cabin floor up to the hatch, NoCollision so it never blocks the hatch
│  │  └─ LadderVolume  Box over the ladder, InteractionVolume
│  │     └─ LadderClimb  Raf Ladder from the ladder's foot to its top, leaning back 11.3°, 6 cm toward the wall so climbers clear the hatch
│  ├─ PilotSeat      SM_ResearchSub_Seat: at the front, facing the window, VehiclePassenger
│  │  ├─ Helm        Raf Vehicle Seat under the hips: Control Id Helm, Sit Height 42, Exit Offset to the left of the seat
│  │  │  ├─ HelmLeftHand   Scene tagged LeftHand and Flat, on the panel's left side, lying along its slope
│  │  │  └─ HelmRightHand  Scene tagged RightHand and Grip, at the panel's joystick, pitched up 15°
│  │  └─ PanelStand  SM_ResearchSub_PanelStand: in front of the seat, turned to face it, VehiclePassenger. Under the seat, so the helm covers it and the panel too
│  │     └─ ControlPanel  SM_ResearchSub_ControlPanel: on the stand's plate, VehiclePassenger
│  ├─ CabinAir       Raf Air Volume
│  │  └─ CabinAirShape SM_ResearchSub_Air: convex cabin and window dome, AirVolume, Visible off
│  ├─ LeftEngine     Child Actor: BP_PodThruster, bracket on the left pylon's pad, Set Owner on
│  ├─ RightEngine    Child Actor: BP_PodThruster_Mirrored, bracket on the right pylon's pad, Set Owner on
│  └─ VerticalThruster  Raf Thruster at the hull's center of mass, X axis up: 12 kN, Can Reverse and Is On on, Default Throttle 0. No mesh and no switch
├─ Upright
├─ Parts
└─ Save
```

The cabin is 2 m wide at the floor, 2.4 m at the waist, 2.1 m tall and 3 m long, with a glass dome at the front (`M_Sub_Glass`, translucent) and a hatch in the roof. The hatch opening is 1.08 m across for a 70 cm character capsule; the collar sits 1 cm inside the hull's hole so the two surfaces never overlap. Parts that may break or move later (the window, the lamps) are their own meshes on the sub's origin, or on their own pivot for the reused lamp; the rest is baked into the shell. Small details don't collide: the shell's Complex Collision Mesh, `SM_ResearchSub_Collision`, has only the body, hatch collar, window frame and pylons, so the antennas, trim, hatch clamps, hoses, rear panels, sensor pod and window bolts have none, and the lamps are `NoCollision`. The lamps glow through `M_Sub_Lamp`'s `Glow` parameter. `SM_ResearchSub_Seat` (`SourceArt/Vehicles/ResearchSub_Seat/SM_ResearchSub_Seat.blend`, built by its `build_seat.py`) is the pilot's seat: pivot on the floor under it, front along X. Its two convex hulls cover the base and pan and the backrest; the cushions are `M_Sub_Fabric`. The seat is the sub's helm: the links carry `Forward` to both engines' `Throttle` and `Right` to the left engine and, with `Scale` -1, the right, so the sub turns by driving them opposite ways, and `Up` to `VerticalThruster`. `SM_ResearchSub_ControlPanel` (`SourceArt/Vehicles/ResearchSub_ControlPanel/SM_ResearchSub_ControlPanel.blend`, built by its `build_control_panel.py`) is the pilot's control panel, 40 cm wide: pivot on the surface under it, front along X, one convex hull for the box, switches, buttons and joystick baked in. It sits on `SM_ResearchSub_PanelStand` (`SourceArt/Vehicles/ResearchSub_PanelStand/SM_ResearchSub_PanelStand.blend`, built by its `build_panel_stand.py`): a floor plate and a leaning post that hold it 62 cm up, over the pilot's knees, with the pivot on the floor under the panel's and one convex hull. Its hardware, buttons and screen are `M_Sub_Chrome`, `M_Sub_Red` and `M_Sub_Screen` (glowing through `Glow`). Players climb the ladder out through the hatch (`Source/Raf/Climbing/README.md`) and stop just above the collar, in the water, where they swim. Its Raf Ladder runs straight from the foot to the top and ignores the bend. The climber's capsule clears the slanted back wall and the hatch's edges by about 2 cm, so after moving the ladder or the hatch, check the climb in PIE. `Lvl_WorldGenTest` has a sub next to the test vehicle.

### Style

New vehicles and parts follow `VehicleStyle.md`: paths that split a surface into metal sheets, screws along the paths, the colours and the wear.

### The second research sub

`SM_ResearchSub2` is the research sub remodelled from a generated reference, with its meshes, normal map and materials in `Content/Vehicles/ResearchSub2/`, built and baked by `SourceArt/Vehicles/ResearchSub2/SM_ResearchSub2.blend`'s `build_research_sub2.py` and `bake_research_sub2.py`.

- `SM_ResearchSub2`: the shell, 16k triangles. Its 57 convex hulls are what characters touch, hollow round the cabin and open at the hatch, so it needs no complex collision. Small details have none.
- `SM_ResearchSub2_Hull`: the physics hull, 11 convex hulls, drawn as themselves for a hidden component.
- `SM_ResearchSub2_Air`: the cabin, the hatch's trunk and the dome, 3 convex hulls, for the air volume's shape.
- `SM_ResearchSub2_Window` (`M_Sub_Glass`, one hull), `SM_ResearchSub2_Hatch` (the lid, pivot on its hinge, one hull) and `SM_ResearchSub2_Ladder` (no collision).
- The grooves, screws and rivets are baked into `T_ResearchSub2_N` on UV channel 0. `M_ResearchSub2` takes `Color`, `Metallic`, `Roughness` and the map, and wears them with a pixel grain and soft grime (`Grain`, `GrainSize`, `Grime`; see `PixelGrainWear.md`), and its `MI_ResearchSub2_*` instances paint the shell, lid and ladder, which share the map's atlas, with `Grain` 0.5 and `Grime` 0.2, half the material's defaults (the user's call, 2026-12-05). The lamps' lenses use `M_Sub_Lamp`.

`BP_ResearchSub2` (`Content/Vehicles`, beside the first sub in `Lvl_WorldGenTest`) is a copy of `BP_ResearchSub` with these meshes. What differs:

```
BP_ResearchSub2 (ARafVehicle)
├─ Hull              SM_ResearchSub2_Hull, Visible off; mass and damping as BP_ResearchSub's
│  ├─ Shell          SM_ResearchSub2, VehiclePassenger, its own convex hulls
│  ├─ Window         SM_ResearchSub2_Window
│  ├─ Hatch          SM_ResearchSub2_Hatch on its hinge, fixed open (pitch 105°, the user's call), VehiclePassenger
│  ├─ LampLeftLight, LampRightLight  the spot lights, in front of the upper lamps built into the shell
│  ├─ Ladder         SM_ResearchSub2_Ladder, vertical; its LadderClimb from the floor to the collar's top (Height 236)
│  ├─ PilotSeat      the first sub's seat, helm and panel, on the cabin floor facing the dome
│  ├─ CabinAir       its CabinAirShape is SM_ResearchSub2_Air
│  ├─ LeftEngine, RightEngine          BP_PodThruster(_Mirrored) on the side pads
│  ├─ LeftTailEngine, RightTailEngine  BP_DuctedThruster on the tail pillar, arms turned in
│  └─ VerticalThruster  at the hull's centre of mass, 36 kN (three times the first sub's, the user's call, 2026-12-05)
├─ Upright, Parts, Save
```

The helm drives it as the first sub, and `Forward` also drives both tail engines; they don't turn it (the user's call, 2026-12-05).

Riding needs a C++ character class: `ARafCharacter` (and so `BP_ThirdPersonCharacter`) has everything. Another character class has to derive from it, or swap in `URafCharacterMovementComponent` with `SetDefaultSubobjectClass` in its constructor (a Blueprint can't change the movement component's class) and copy `ARafCharacter`'s `BaseChange`, `IsBasedOnActor` and `PreReplication` overrides. A `RafVehiclePassengerComponent` tells gameplay which vehicle it rides.

## Testing

Place **BP_TestVehicle** (`Content/Vehicles`) slightly above the floor and play; `Lvl_ThirdPerson` and `Lvl_WorldGenTest` have one. The Output Log shows `LogRaf` lines when characters start or stop riding. It sits still until a player steers from the helm; the engines inside the room need starting first (`Source/Raf/VehicleParts/README.md`). To make it drift back and forth on its own, tick `Motion Enabled` on its Test Motion component, or place the C++ **Raf Test Vehicle**, which has no engines and drifts by default. For a fall test, set `Enable Gravity After` on the Test Motion component.

The door starts open. Look at it and press E to close it; `Source/Raf/Interaction/README.md` lists the input and HUD assets this needs. To start with it closed, untick **Is On** on the placed vehicle's DoorToggle component.

The helm: look at the console on the front wall and press E ("take the helm"). Move forward and back drives the started engines, left and right turns with the side engines, and Jump and Crouch go up and down. E again leaves the helm ("leave the helm"), wherever you look. `LogRaf` shows who sat down and stood up. With 2 players, check that the other window shows the helmsman at the console, that a taken helm shows no prompt, and that the vehicle stops when the helmsman opens the menu, leaves the game or turns on `raf.Debug.Noclip`.

The sub's seat: in `BP_ResearchSub`, look at the pilot's seat and press E. The character sits, hips on the seat, feet on the floor, left hand flat on the panel, right hand around the joystick, and both windows show it. Forward and back drive both engines, left and right turn, and Jump and Crouch go up and down at about 1.2 m/s. Nothing needs starting. E again stands up to the left of the seat. A saved world keeps the links and engine states it was saved with, so test in a fresh one.

`BP_ResearchSub2`: the same, from its seat. Forward also spins both tail engines, and Jump and Crouch push it with three times the thrust. Climb its ladder out through the open hatch.

For multiplayer, play as Listen Server with 2 players and compare the vehicle in both windows while its engines run. These debug views help:
- `raf.Vehicles.Debug 1` shows above each character, from that window's state, its net role, the vehicle it rides, its movement base, and how far it stays based in the air. For riders it adds an arrow for the velocity a jump-off would take (half a second of travel) and a point at the hull's center of mass.
- `p.Chaos.DebugDraw.Enabled 1` with `p.Net.DebugDraw.ShowRepMode 1` marks where clients receive states: yellow for Predictive Interpolation, green for the old Default mode.
- `np2.PredictiveInterpolation.DrawDebugTargets 1` draws the received targets large and the extrapolated ones small.
- `p.Resim.RewindBeforeAdvance` in a window's console prints 0 if the config reached it.
- For corrections, add lag (Editor Preferences > Level Editor > Play > Multiplayer Options > Enable Network Emulation, or `NetEmulation.PktLag 50` in each window) and `p.NetShowCorrections 1`, which draws a capsule where the server corrected a character.

**Joining late.** Drive the vehicle away from where the level places it and stop the engines. Make the client leave and come back (`raf.Debug.ExecOn 1 disconnect`, then `raf.Debug.ExecOn 1 open 127.0.0.1:17777`): the client sees the vehicle where the host has it, within about a centimeter. Start an engine and both stay together. Then stop PIE and play again, so the world loads from its save: the client sees the vehicle at its saved place, not the level's.

## Not done yet

- **Impact inertia** (passengers thrown around on hits) and **gravity alignment** to the vehicle's tilt, deferred on purpose (the user's call).
- **Further multiplayer smoothing.**
  - Physics Prediction and async physics (see "Networking"), and the Resimulation replication mode, which needs Physics Prediction. All three are deferred on purpose (the user's call).
  - Smoothing other players aboard beyond what character movement does, deferred on purpose (the user's call). The user's idea is to position simulated proxies relative to the vehicle. `ACharacter`'s `ReplicatedBasedMovement` already covers much of that: it replicates simulated characters' positions relative to their base.
  - The correction when a client boards or leaves a moving vehicle (see "Riders under latency"). A short window around vehicle changes in which the server trusts the client's position within a tolerance would hide it. The engine's `p.ClientAuthorityThresholdOnBaseChange` and `p.MaxFallingCorrectionLeash` (both 0, so off, by default) look like a ready-made version, but are untested; they apply to every character on every moving base.
- **Swimming out of a moving vehicle** loses its velocity: the engine hands over a base's velocity only when the character starts falling.
- **Walking between a moving vehicle and other ground** where there's air switches frames without converting velocity, so the character picks up or drops the vehicle's velocity at once. Only landings convert it.
- **A crewmate below a character in the air ends its riding** until it lands (see "Stays based in the air"). The character keeps the vehicle's velocity, so this shows only while the vehicle accelerates or turns, and as the boarding and leaving corrections for a client under latency (see "Riders under latency"). `OnVehicleChanged` fires twice. With `ARafCharacter`'s jump (about 1.3 m) nobody clears a standing crewmate, so it takes higher ground, such as a ladder or a second deck. Fix it before gameplay keys state on riding (inside or outside, oxygen): `URafCharacterMovementComponent::UpdateBasedMovement` would replace the engine's in-air check with one that also keeps riders over crewmates who ride the vehicle, and moves a character based on a crewmate onto the hull once that crewmate isn't below it.
- **A vehicle whose level is hidden but stays loaded** (a sublevel made invisible, or a data layer set to Loaded) comes back without collision: the stream-out handler turns it off, and nothing turns it back on. No map does that yet.
- **Physics props, item drops, ragdolls and projectiles inside a vehicle** collide with the hull.
- **Seats:** clips for sitting down and standing up; more finger poses than `Grip` and `Flat`, and hands that move with the input; a seated player comes back from a save standing at the seat, inside a chair's collision; a helm with keys of its own would add a mapping context while seated.
- **AI navigation on vehicles** and **passenger weight** affecting the vehicle.
