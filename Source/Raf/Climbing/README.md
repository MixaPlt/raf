# Climbing

Players climb ladders: they look at one and press Interact to get on, climb with forward and back, and get off at the top, at the foot or with Jump. It works for a listen server and its clients, and on moving vehicles.

## The user's calls

- **Getting on** is an interaction: look at the ladder and press Interact (2026-12-02).
- **Controls:** forward climbs up and back climbs down, wherever the camera looks; sideways does nothing (2026-12-02).
- **Getting off:** past the top, the character glides onto the landing, never jumps there; at the foot it steps off and walks; Jump lets go anywhere, with a small push away from the ladder (2026-12-02).
- **No prompt while climbing:** ladders show nothing to a climber, not even a greyed-out prompt or an outline (2026-12-02).
- **Test ladder:** built into `ARafGreyboxVehicle` in C++, up to a shelf inside the room, so it's tested aboard a moving vehicle (2026-12-02).

## Files

| File | What it is |
|---|---|
| `RafLadderComponent` | `URafLadderComponent` (Raf Ladder): an interactable that marks a ladder's foot, height, how far out climbers hang and where they step off at the top. `raf.Climbing.Debug`. |

Elsewhere, in `Source/Raf`:

| File | What it does for climbing |
|---|---|
| `RafCharacterMovementComponent` | The climbing modes, their tunables, and the move data that carries ladders between client and server. |
| `RafCharacter` | `DoMove` turns forward and back into up and down while climbing. |
| `Interaction/RafInteractable`, `Interaction/RafInteractorComponent` | `InteractLocally`, which lets the ladder handle the press on the player's machine, and the empty prompt that hides ladders from climbers. |
| `Vehicles/RafGreyboxVehicle` | The test ladder: a shelf in the front left corner with a ladder up its back face. |
| `ABP_Unarmed` (`Content/Characters/Mannequins/Anims/Unarmed`) | Turns foot IK off while climbing (see Animation). |

## How it works

### The ladder

A Raf Ladder sits at the ladder's foot: X points out toward the climber, Z up the ladder. A climber's capsule center hangs `StandOffDistance` out along X while its feet move from the foot up to `Height`, the landing. At the top it steps off `TopExitDistance` past the ladder, against X.

It's an interactable, so it covers what it's attached to (see the Interaction README). Rungs are hard to aim at, so it usually goes under a box with the `InteractionVolume` preset over the whole ladder, and the rungs have no collision.

### Climbing

Climbing is `MOVE_Custom` in `URafCharacterMovementComponent`: `ERafCustomMovementMode::Climbing` on the ladder, then `ClimbingOff` while getting off at the top. `IsClimbing` covers both.
- **Getting on** works from the floor, from the landing at the top, falling or swimming. The character moves onto the ladder at `ClimbOnSpeed` before it climbs, so one who got on at the top doesn't climb down into the landing.
- **Climbing** moves along the ladder at `ClimbSpeed`. The climber faces the ladder.
- **At the top,** climbing up gets off, if the capsule fits on the landing: a closed hatch keeps the climber on the ladder. `ClimbingOff` moves it at `ClimbOffSpeed` straight up until its feet clear the landing's edge, then across, and it walks from there. It carries on without input.
- **At the foot,** climbing down walks, as does climbing down onto a floor.
- **Jump** lets go anywhere, falling with `ClimbLetGoSpeed` away from the ladder.
- **No prompt:** while the character climbs, every ladder returns an empty prompt, which hides it.

Every move works out its path from the ladder's current place, so climbing follows a moving vehicle, and a replay takes the same path.

### Riding

A climber is based on the first primitive its ladder is attached under. On a vehicle, `SetBase` turns that into the hull, so the climber rides as walkers do, and a climber who lets go keeps riding in the air as a jumper does. Entering a custom mode clears the base, so every climbing move sets it again.

### Who runs what

Getting on, climbing and getting off are all predicted moves:

| Where | What happens |
|---|---|
| Owning client | Interact on a ladder calls its `InteractLocally`, which asks the movement component to get on (`RequestClimb`). The next move gets on, and carries the ladder to the server in its move data (`FRafCharacterNetworkMoveData`). Moves that ask are never combined. |
| Server | Takes the ladder from the client's move and gets on in the same move, if the ladder is enabled, the character is walking, falling or swimming, and the ladder is within the interactor's reach plus its `ServerDistanceTolerance`. A correction names the ladder the server's copy climbs (`FRafCharacterMoveResponseDataContainer`), so the client's replay climbs it too. |
| Host | Gets on in its next move, like a client, without the network. |
| Other machines | Simulated proxies get the mode, the base and the velocity from replication, and carry on with that velocity between updates. They have no ladder. |

A late joiner sees climbers through the same replication. The ladder's actor must replicate, so the server and clients can name it.

### Animation

Climbers play the idle animation for now. `ABP_Unarmed`'s `UpdateSwimming` sets `FootIKAlpha` to 0 while swimming or in any custom movement mode, which turns off the foot IK Control Rig. Otherwise, near the foot of a ladder its traces find the floor and pull the body down to it while the capsule and camera climb.

### Debugging

`raf.Climbing.Debug 1` draws every ladder: the ladder itself and an arrow out of it (orange), the line climbers' capsule centers follow (yellow) and where they stand after getting off at the top (a green capsule). Above each climber it writes this machine's role, the movement mode and the ladder; simulated proxies show no ladder. The server logs a `LogRaf` line for each request it turns down.

## Making a ladder

1. In an actor with Replicates on (a vehicle, an attachment, a room), add the ladder's mesh with no collision.
2. Add a box with the `InteractionVolume` preset over the ladder, and a **Raf Ladder** under it.
3. Move the Raf Ladder to the ladder's foot, X pointing out toward the climber, and set **Height** to the landing's height above the foot.
4. In PIE, turn on `raf.Climbing.Debug` and check that the green capsule stands on the landing.

For a leaning ladder, pitch the Raf Ladder so Z runs up the ladder (`BP_ResearchSub`'s leans back 11.3°). At a landing the green capsule then sits lower, by about `TopExitDistance` × sin(lean), so raise **Height** until it clears the landing.

Aboard a vehicle, the box and meshes need the presets in the Vehicles README; the box's `InteractionVolume` is query-only, so it doesn't weld into the hull. A ladder in an attachment mounted with a Child Actor component works the same way.

## Testing

`BP_GreyboxVehicle` has a 1.5 m shelf in its front left corner with a ladder up its back face. In PIE with Net Mode "Play As Listen Server" and 2 players, in a fresh or saved world, with `raf.Climbing.Debug 1` in both windows:
1. **Getting on:** walk to the ladder and look at it: the prompt says "climb ladder". Press Interact. The client's character gets on at once, without a pause, as the host's does. Both windows show it on the ladder.
2. **Climbing:** hold forward: it climbs, and glides onto the shelf at the top in about half a second. No prompt shows while it climbs. The other window sees it climb smoothly.
3. **From the top:** on the shelf, look at the ladder, press Interact and hold back right away: it moves onto the ladder, climbs down, and walks off at the floor.
4. **Jump:** get on, climb halfway and press Jump: it drops off, pushed away from the ladder.
5. **Aboard a moving vehicle:** start an engine (see the VehicleParts README) and repeat 1 to 4 in both windows. Climbers stay on the ladder while the vehicle moves and turns, in their own window and in the other.
6. **Late joiner:** with the host on the ladder, a client that joins sees it there.

`BP_ResearchSub` (in `Lvl_WorldGenTest`) has a leaning ladder up through its hatch: climbing out of the top leaves the climber swimming above the hatch, and a swimmer there gets on with Interact and climbs down into the cabin.

With `NetEmulation.PktLag 100` and `p.NetShowCorrections 1`, getting on and off should draw no corrections.

## Not done yet

- **Animations.** Climbers play the idle animation. The plan: Mixamo's Climbing Ladder and Climbing To Top, retargeted like the swim clips, picked in the animation Blueprint by `IsClimbing` and the custom mode.
- **Saving a climber:** a player saved on a ladder comes back off it, where they were, and drops to the floor.
- **Ladders in generated structures** that exist on each machine separately, which the server can't name to clients.
