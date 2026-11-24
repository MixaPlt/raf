# Swimming

Players swim in water and walk where there's air: inside submarine segments and the rooms of structures.

**Planned, not built yet.** Only the calls below are the user's; the rest is the proposed implementation.

## The user's calls (2026-11-18)

- **No sea surface:** players can't reach it.
- **Air volumes are submarine segments,** of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside.
- **Flooding** (segments that drown, so players inside must swim) is context only: not part of this plan.
- **Openings** (2026-11-24): there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends.
- **Steering:** swimmers go where the camera looks. Jump and Crouch move them up and down (2026-11-24).
- **Buoyancy:** idle swimmers hang still.
- **Stopping** (2026-11-24): a swimmer who lets go stops within about a meter.
- **Outside a moving submarine:** nothing for now.
- **Drops** (2026-11-24): not part of this plan. They behave in water as in air.
- **`IsInWater`** (2026-11-24) answers only yes or no. A feature that needs more gets a function of its own.

## Files

New, in this folder:

| File | What it is |
|---|---|
| `RafWaterSubsystem` | The world subsystem: `IsInWater`, the `raf.Swimming.Debug` view, the `AirVolume` channel's constant, and `ARafWaterVolume`, the water volume swimmers are in. |

Changed code:
- `RafCharacterMovementComponent` (`Source/Raf`): `GetPhysicsVolume` returns the water volume in water, and each move on the server and the owning client starts a walking or falling character in water swimming.
- `RafCharacter`: `DoMove` steers swimmers by the camera, the new `DoSwimVertical` moves them up or down while Jump or Crouch is held, and the constructor sets Braking Deceleration Swimming. A Crouch Action property joins the other input actions.
- `Vehicles/RafGreyboxVehicle` and `World/RafGreyboxRoom`: an `AirVolume` box.
- `Save/RafSaveSubsystem.cpp`: players restored in water don't wait for ground.
- `World/RafWorldDebug.cpp`: `raf.World.GoToMegastructure`'s help no longer calls it the only way into a room.
- `Config/DefaultEngine.ini`: the `AirVolume` object channel and preset.
- `Raf.Build.cs`: this folder.

Assets, through Unreal MCP:
- `Content/Input/Actions/IA_Crouch`: new, rebindable as `Crouch` under Movement (the Settings README's "A new rebindable action").
- `IMC_Default`: `IA_Crouch` on C, and on the gamepad's right face button with Ignore Settings.
- `BP_ThirdPersonCharacter`: its Crouch Action.
- `WBP_Settings`: `Crouch` after `Jump` in Key Binding Order.

Docs that the change makes untrue, updated with it:
- `.claude/rules/Swimming.md` and its line in `AGENTS.md`: no longer planned. The rules file says every inside needs an air volume and names the `AirVolume` channel (`ECC_GameTraceChannel2`), and its `paths` gain the changed files and `RafWorldGenerator`, which `IsInWater` reads.
- `ConsoleCommands.md`: a Swimming section, and `raf.World.GoToMegastructure`'s entry.
- Vehicles rules and README: riding on the roof (only where there's air), and collision under the hull (air volumes get `AirVolume`, not `NoCollision`). In the README, Making a vehicle's "riding needs nothing else" holds only where there's air.
- World README: "Getting into rooms" and Plan's open question about it (players swim there), the far chunks test (a client 150 m away swims), and "Holding players until the ground exists" (players in water don't fall).
- Save rules and README: Waiting for ground, "holding new players" under Not done yet, and the README's Generated terrain test, whose host now swims and doesn't wait.
- Inventory README: its drops test, which needs ground to walk on: `Lvl_ThirdPerson`.
- Settings rules and README: Crouch joins the rebindable keys, in the README's key table and its Controls test.

## How it works

### Where water is

`URafWaterSubsystem::IsInWater(Point)` follows the same rule on every machine:
1. Inside an air volume: air.
2. Anywhere else: water in a level with a world generator, air in any other level, such as `Lvl_ThirdPerson`.

There's no sea surface, so the Biomes' sea level (200 m in `DA_BiomeLibrary`) doesn't matter here: above it is water too. A character is in water when its capsule's center is, as with the engine's physics volumes.

### Air volumes

An air volume is any shape with the `AirVolume` collision preset: a Box, Sphere or Capsule collision component, or a static mesh's simple collision (boxes, spheres, capsules and convex hulls; complex collision doesn't count). No Raf class is needed.
- The preset is query only, on an object channel of its own (`ECC_GameTraceChannel2`, default Ignore), and ignores every channel, so nothing walks on it, traces it or overlaps it. `IsInWater` asks one point overlap test for that object type.
- Under a vehicle's hull it's query only, so it moves with the hull without welding into it or changing its mass.

`ARafGreyboxVehicle` and `ARafGreyboxRoom` each get a box named `AirVolume` that fills the room out to the outside of its walls (12.4 × 6.4 × 3.6 m, from the floor's top to the roof's underside), so a doorway is the water's edge.

### Swimming

Swimming is the engine's own `MOVE_Swimming`, predicted and corrected like any movement mode. Physics volumes are level brushes, so a vehicle can't carry one. Instead:
- When play starts, the subsystem spawns one water volume on each machine: `ARafWaterVolume`, a default physics volume with Water Volume on and no shape. Like the world's own default volume, it doesn't replicate, and the engine's checks for which volume a component is in skip it.
- `URafCharacterMovementComponent::GetPhysicsVolume` returns it whenever `IsInWater` is true at that moment. The engine's own checks then see the water: possession, landing, teleports, and a swimmer leaving the water, who starts falling.
- At the start of every move, on the server and the owning client, a walking or falling character in water starts swimming. The engine would otherwise start swimming only on entering a placed water volume. Other players' copies take the movement mode the server replicates.

The water volume has no surface, so a swimmer always counts as fully under water, and at Buoyancy 1 the water cancels gravity: idle swimmers hang still. The capsule stays upright.

**Controls.** In water, `ARafCharacter::DoMove` moves forward along the camera's direction, pitch included, and sideways along the level. Holding Jump moves a swimmer straight up, and holding Crouch, a new action (`IA_Crouch`, C by default), straight down: both call `DoSwimVertical`, which adds movement input as `DoMove` does. The engine doesn't jump a swimmer, so Jump's own binding stays. On foot, Crouch does nothing yet.

**Tuning** stays on the engine's properties: Max Swim Speed and Braking Deceleration Swimming on the movement component, and Default Fluid Friction in Project Settings > Engine > Physics. `ARafCharacter`'s constructor sets Braking Deceleration Swimming to 400 cm/s² (the engine's is 0), beside the template's other movement values: a swimmer who lets go at Max Swim Speed (300 cm/s) stops in 0.9 m, in about 0.6 s. Buoyancy must stay 1 and Can Swim on: they're requirements, not tuning.

### Who runs what

- Every machine has the same air volumes, since vehicles and megastructures replicate with them, and the same rule, so nothing new replicates.
- The owning client and the server both ask during each move, so swimming is predicted. Where they disagree, as at the doorway of a moving vehicle, the server's movement mode wins through an ordinary correction.
- Other players, late joiners included, see swimming through the character's replicated movement mode.

### Saving

Players restored in water float, so `URafSaveSubsystem` doesn't hold them waiting for ground. Nothing new is saved.

### Debugging

`raf.Swimming.Debug 1` draws every air volume. Above each character it shows, from that window's state, whether the character is in water and its movement mode.

## Making content

Give each segment or room an air volume: add a Box, Sphere or Capsule Collision component under the vehicle's hull, or the structure's root, sized to fill the inside out to the outside of the walls, and set its Collision Presets to `AirVolume`. For other shapes, use a static mesh with simple collision, the `AirVolume` preset and Hidden in Game ticked. In a level with a world generator, a segment or room without one is full of water.

## What changes for players

- In `Lvl_WorldGenTest`, players swim everywhere outside the greybox vehicle and rooms. They still spawn inside the greybox, at the Player Start, and walk there. They can swim to the floating rooms, and they can't stand on a vehicle's roof any more.
- In water, Jump moves swimmers up and the new Crouch key (C) moves them down. Crouch shows after Jump on the settings screen's Controls tab, and does nothing on foot yet.
- Walking, jumping and riding inside the greybox vehicle and rooms stay as they are, and so does all of `Lvl_ThirdPerson`.
- Swimmers use the walking animations: the template's anim Blueprint has none for swimming.

## Testing

Build with the editor closed (the editor build), since this adds classes. Then check that `BP_ThirdPersonCharacter`'s movement component doesn't override Braking Deceleration Swimming, Buoyancy or Can Swim.

In `Lvl_WorldGenTest`, with Net Mode "Play As Listen Server" and 2 players, and Editor Preferences > General > Raf Save > Save In PIE off for steps 1 to 5, so each run starts fresh:
1. Both players spawn inside the greybox and walk. Each walks out through the open back door and swims. When they let go, they stop within about a meter, then hang still. Holding forward moves them where the camera looks, up and down included, and strafing stays level. Holding Jump moves them straight up, and holding Crouch (C) straight down. Each window shows the other player swimming the same way.
2. Swim back in through the door: the player drops to the floor and walks. With `raf.Swimming.Debug 1`, both windows draw the same air volume and agree on each character.
3. The host swims outside the back door while the client leaves and joins again: the client sees the host swimming.
4. Start the greybox's engines. Run `NetEmulation.PktLag 50` and `p.NetShowCorrections 1` in each window, and walk around inside while it moves: everyone keeps walking. The client walks out through the back door: it swims and is left behind, with at most a correction at the doorway, and the host sees it swim.
5. `raf.World.GoToMegastructure` puts the host inside the nearest room, walking. Open the door, walk out, and swim; swim back in, and walk.
6. With Save In PIE on, swim out of the greybox and stop while swimming. Play again: the player is back where they were and swims at once, and the log has no `waits for the terrain under it` line for them.
7. In `Lvl_ThirdPerson` everything walks as before, and Crouch does nothing. The settings screen's Controls tab lists Crouch (C) after Jump.

## Not done yet

- **Airlocks** that fill with water when opened (the user's call). Until then, a doorway is the water's edge.
- **Leaving a moving vehicle into water** keeps none of its speed, since starting to swim always ends riding (the Vehicles README's "Swimming out of a moving vehicle"). Nothing for now outside a moving submarine (the user's call).
