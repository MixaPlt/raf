# Vehicles

Physics-driven vehicles that characters can ride inside or on top of. Example: a submarine that falls and hits walls while players walk around inside it.

## Files

| File | What it is |
|---|---|
| `RafVehicle` | Abstract base actor: a simulated `Hull` (the root, a static mesh whose simple collision is the physics shape), a `BoardingVolume`, `Parts`, which runs the vehicle's parts such as thrusters (`Source/Raf/VehicleParts/README.md`), and `Save`, which saves it with the world (see "Saving"). Sets up how the hull replicates (see "Networking"). Subclass it in Blueprint to make a vehicle. |
| `RafVehiclePassengerComponent` | Lives on characters (already on `ARafCharacter`). Binds the character to a vehicle while it's inside that vehicle's boarding volume. |
| `RafVehicleTestMotionComponent` | Debug driver: pushes the vehicle back and forth and swings its yaw, with optional self-righting and delayed gravity. The self-righting runs on every machine; the drift and delayed gravity only on the server. |
| `RafGreyboxVehicle` | Test vehicle: a floating room built from engine cubes, with a sliding door at the back that players open and close through the interaction system, a ceiling light and a test motion component. Its hull is a box swapped in from C++. `BP_GreyboxVehicle` (`Content/Vehicles`) is the one to place: it mounts two `BP_Thruster` attachments, each with its own switch, and turns the test motion's drifting off. |

## How it works

### Two kinds of collision

The collision presets are defined in `Config/DefaultEngine.ini`:

| Preset | Used for | Behavior |
|---|---|---|
| `VehicleHull` | The hull and any extra hull shapes | Query and physics, object type Vehicle. Collides with the world, physics objects and other vehicles. Ignores characters, Visibility, Camera and Interaction. |
| `VehiclePassenger` | Everything characters walk on: floors, walls, decks, outer surfaces | Query only, object type WorldDynamic. Blocks characters and traces, and never affects the vehicle's physics. |
| `VehicleBoarding` | The boarding volume | Query only. Overlaps characters and nothing else. |

Rules:
- **The hull uses simple collision only.** Any static mesh works, as long as its simple collision (boxes, spheres, capsules, convex hulls) outlines the vehicle. A mesh set to "Use Complex Collision As Simple" can't simulate. `RafVehicle` logs a warning at play start if the hull has no usable simple collision.
- **C++ subclasses can change the hull's type.** Pass another primitive class (box, sphere, capsule) to `ObjectInitializer.SetDefaultSubobjectClass<T>(ARafVehicle::HullComponentName)` in the subclass constructor, as `RafGreyboxVehicle` does. Blueprints can't change it.
- **Query-only children follow the hull without being welded into its body.** That's why passenger collision can use complex (per-polygon) collision without changing the vehicle's mass or physics.
- **Children with physics collision are welded into the hull body.** Give extra hull shapes the `VehicleHull` preset. Everything else should be `VehiclePassenger` or `NoCollision`, otherwise characters push the vehicle around. `RafVehicle` logs a warning at play start for any such component.
- **Welding only passes up through primitives.** Every component between a hull shape and the hull must be another hull shape or a primitive with no collision. A scene component or a passenger mesh in between stops the weld, and the shape then adds nothing to the vehicle's shape or mass. `RafVehicle` logs a warning at play start for hull shapes that didn't weld.
- **The vehicle never affects the navmesh.** `OnConstruction` turns off "Can Ever Affect Navigation" on all its components.

### Boarding

When a character's capsule enters `BoardingVolume`, the vehicle calls `URafVehiclePassengerComponent::EnterVehicle`. While the character is aboard, its movement component uses:
- **`bStayBasedInAir`:** the character stays based on the vehicle while jumping or falling, so it keeps moving with it. A jump lands on the same spot of a moving floor. The base is kept while the vehicle's floor is within `PassengerStayBasedInAirHeight` below the character.
- **`bBaseOnAttachmentRoot`:** the character is based on the hull itself, so leaving the vehicle adds both its linear and angular velocity.
- **`bBasedMovementIgnorePhysicsBase`:** the vehicle's own walls don't block the character while it follows a turning vehicle.

On exit, the character's own settings come back. A character that leaves mid-air takes the vehicle's velocity with it. Moving between overlapping vehicles switches straight from one to the other.

Character movement already follows physics-simulated bases after the physics step, so no tick-group changes are needed.

Make the boarding volume cover the jump height above every walkable surface. The engine doesn't subtract a vehicle's velocity when a character lands back on it, so a character that drops out of the volume mid-jump and lands on the deck lurches forward.

### Networking

The hull simulates on every machine, and the server's physics state (location, rotation and velocities) replicates to clients. `RafVehicle` sets up three things that keep clients' hulls smooth:
- **Predictive Interpolation,** the actor's Physics Replication Mode.
  - A client moves the last state it received forward at that state's velocity and steers its hull towards it. It blends the velocities over about one update interval and eases out the remaining offset over at least 0.1 s plus the round trip.
  - It leaves the hull alone within 1 cm and 1.5° of the received state, and snaps it only when the hull gets stuck.
  - Clients see their vehicle about one one-way latency behind the server's.
- **The vehicle's own forces run on every machine.** Parts push each machine's copy of the hull from their replicated state (`Source/Raf/VehicleParts/README.md`), and the test motion's self-righting runs everywhere too. Between updates, a client's hull moves as the server's does, so there's little to correct. Forces that only the server applies, like the test motion's drift and delayed gravity, reach clients only through correction, a little late.
- **Finer replicated movement.** Rotation replicates as 16-bit components, and location and velocities to one decimal. The engine's defaults step rotation by 1.4°, which is about 12 cm at 5 m from the center, and round angular velocity to whole degrees per second.

Epic recommends one replication mode for all physics objects that interact; item drops still use Default. Physics Prediction (Project Settings) and async physics are off, though Epic recommends them for the best Predictive Interpolation results.

### Saving

Every vehicle has a Raf Save component, `Save`, so the world save (`Source/Raf/Save`) keeps:
- the hull's transform and its linear and angular velocity, so a swimming vehicle carries on after a load
- the SaveGame state of its components and attachments: the parts' on/off state, health and thrust, the links, and toggles such as the greybox door

Players aboard are saved relative to the vehicle, so a player who returns after it flew on comes back on its deck. Nothing about saving runs on clients: the restored hull reaches them through physics replication.

## Making a vehicle

1. Create a Blueprint subclass of `RafVehicle`.
2. Assign `Hull` a mesh whose simple collision outlines the vehicle. Set it up in the Static Mesh editor (for example, Collision → Auto Convex Collision) or import `UCX_` shapes. If the mesh is only a collision proxy, untick **Visible**. Set mass, damping and gravity in its Physics section. To extend the shape, attach primitives with the `VehicleHull` preset to `Hull` or to another hull shape.
   For art that uses complex collision as simple, like `SM_Body` from Landing_Craft_2, duplicate the mesh, set the copy's Collision Complexity back to the project default, generate convex collision, and use the copy as a hidden hull.
3. Add visual meshes under `Hull` and set them to **Movable**. Meshes characters should collide with get `VehiclePassenger`; the rest get `NoCollision`. Meshes set to "Use Complex Collision As Simple" (like `SM_Body` from Landing_Craft_2) work well as passenger collision but can't be the physics hull.
4. Size `BoardingVolume` to the hull plus about 1 m on the sides and at least 2.5 m above the highest deck.
5. To move it, mount attachments such as `BP_Thruster` with Child Actor components (`Source/Raf/VehicleParts/README.md`). For a quick test without attachments, add the **Raf Vehicle Test Motion** component.

Characters need a `RafVehiclePassengerComponent` to board. `ARafCharacter` (and so `BP_ThirdPersonCharacter`) has one. The Combat, Platforming and SideScrolling characters don't.

## Testing

Place **BP_GreyboxVehicle** (`Content/Vehicles`) slightly above the floor and play; `Lvl_ThirdPerson` has one. The Output Log shows `LogRaf` lines when characters board or leave. It sits still until a player starts one of its engines (`Source/Raf/VehicleParts/README.md`). To make it drift back and forth on its own, tick `Motion Enabled` on its Test Motion component, or place the C++ **Raf Greybox Vehicle**, which has no engines and drifts by default. For a fall test, set `Enable Gravity After` on the Test Motion component.

The door starts open. Look at it and press E to close it; `Source/Raf/Interaction/README.md` lists the input and HUD assets this needs. To start with it closed, untick **Is On** on the placed vehicle's DoorToggle component.

For multiplayer, play as Listen Server with 2 players and compare the vehicle in both windows while its engines run. Two debug views help:
- `p.Chaos.DebugDraw.Enabled 1` with `p.Net.DebugDraw.ShowRepMode 1` marks where clients receive states: yellow for Predictive Interpolation, green for the old Default mode.
- `np2.PredictiveInterpolation.DrawDebugTargets 1` draws the received targets large and the extrapolated ones small.

## Not done yet

- **Impact inertia** (passengers thrown around on hits) and **gravity alignment** to the vehicle's tilt.
- **Further multiplayer smoothing.**
  - Physics Prediction and async physics (see "Networking").
  - Smoothing other players aboard beyond what character movement does, which already replicates simulated characters' positions relative to their base.
- **Physics props, ragdolls and projectiles inside a vehicle** collide with the hull.
- **AI navigation on vehicles**, **a helm**, and **passenger weight** affecting the vehicle.
