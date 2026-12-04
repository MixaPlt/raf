# Climbing

Players climb ladders: they look at one and press Interact to get on, climb with forward and back, and get off at the top, at the foot or with Jump. It works for a listen server and its clients, and on moving vehicles.

## The user's calls

- **Getting on** is an interaction: look at the ladder and press Interact (2026-12-02). The character climbs only once it reaches the ladder; anything in the way stops it there, off the ladder (2026-12-04). The prompt shows only within two capsule widths of the ladder, in front or behind (2026-12-04).
- **Controls:** forward climbs up and back climbs down, wherever the camera looks; sideways does nothing (2026-12-02).
- **Getting off:** past the top, the character glides onto the landing, never jumps there; at the foot it steps off and walks; Jump lets go anywhere, with a small push away from the ladder (2026-12-02). At the top, the glide moves only while the player pushes forward, and back returns to the ladder: players never lose control (2026-12-03).
- **No prompt while climbing:** ladders show nothing to a climber, not even a greyed-out prompt or an outline (2026-12-02).
- **Test ladder:** built into `ARafGreyboxVehicle` in C++, up to a shelf inside the room, so it's tested aboard a moving vehicle (2026-12-02).
- **Animation:** Mixamo's Climbing Ladder, played by the climb: a climber that stops holds its pose, and climbing down plays it backward. Climbing is about twice as fast as the clip's own pace (2026-12-02).
- **Top exit:** the climb plays up to the landing, then no walk step plays while the character gets off (2026-12-03). No clip for getting on for now (2026-12-02).
- **No debug drawing** (2026-12-03).

## Files

| File | What it is |
|---|---|
| `RafLadderComponent` | `URafLadderComponent` (Raf Ladder): an interactable that marks a ladder's foot, height and where climbers step off at the top. |

Elsewhere, in `Source/Raf`:

| File | What it does for climbing |
|---|---|
| `RafCharacterMovementComponent` | The climbing modes, their tunables, and the move data that carries ladders between client and server. `GetRafCustomMovementMode` tells the animation Blueprint which mode it's in. |
| `RafCharacter` | `DoMove` turns forward and back into up and down while climbing. |
| `Interaction/RafInteractable`, `Interaction/RafInteractorComponent` | `InteractLocally`, which lets the ladder handle the press on the player's machine, and the empty prompt that hides ladders from climbers. |
| `Vehicles/RafGreyboxVehicle` | The test ladder: a shelf in the front left corner with a ladder up its back face. |
| `ABP_Unarmed` (`Content/Characters/Mannequins/Anims/Unarmed`) | Plays the climb clip, and turns foot IK off while climbing (see Animation). |
| `MM_Ladder_Climb` (`Content/Characters/Mannequins/Anims/Climb`) | The climb clip, retargeted from Mixamo's Climbing Ladder (see Animation). |

## How it works

### The ladder

A Raf Ladder sits at the ladder's foot: X points out toward the climber, Z up the ladder. A climber's capsule hangs just clear of the ladder along X, its radius plus 3 cm, so any width fits, while its feet move from the foot up to `Height`, the landing. At the top it steps off `TopExitDistance` past the ladder, against X.

It's an interactable, so it covers what it's attached to (see the Interaction README). Rungs are hard to aim at, so it usually goes under a box with the `InteractionVolume` preset over the whole ladder, and the rungs have no collision. It shows its prompt only to characters whose center is within `ClimbOnDistance` capsule widths of it along X, in front or behind.

### Climbing

Climbing is `MOVE_Custom` in `URafCharacterMovementComponent`: `ERafCustomMovementMode::ClimbingOn` while getting on, `Climbing` on the ladder, then `ClimbingOff` while getting off at the top. `IsClimbing` covers all three.
- **Getting on** works from the floor, from the landing at the top, falling or swimming. `ClimbingOn` moves the character straight onto the ladder at `ClimbOnSpeed`, and climbing starts once it's there. Anything in the way stops it where it hit, walking, or swimming in water.
- **Climbing** moves along the ladder at `ClimbSpeed`. The climber faces the ladder.
- **At the top,** climbing up gets off, if the capsule fits on the landing: a closed hatch keeps the climber on the ladder. `ClimbingOff` moves it only while the player pushes, at `ClimbOffSpeed`: forward goes straight up until its feet clear the landing's edge, then across to `TopExitDistance` past the ladder, just onto the landing, where it walks with no speed of its own; back returns to the ladder and climbs down. With no input it stays where it is.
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
| Server | Takes the ladder from the client's move and gets on in the same move, if the ladder is enabled, the character is walking, falling or swimming, the ladder is within the interactor's reach, and the character within the ladder's `ClimbOnDistance`, each plus the interactor's `ServerDistanceTolerance`. A correction names the ladder the server's copy climbs (`FRafCharacterMoveResponseDataContainer`), so the client's replay climbs it too. |
| Host | Gets on in its next move, like a client, without the network. |
| Other machines | Simulated proxies get the mode, the base and the velocity from replication, and carry on with that velocity between updates. They have no ladder. |

A late joiner sees climbers through the same replication. The ladder's actor must replicate, so the server and clients can name it.

### Animation

`ABP_Unarmed` plays `MM_Ladder_Climb` while `GetRafCustomMovementMode` is `Climbing`:
- **Driven by the climb.** `UpdateClimbing`, called after `UpdateSwimming`, moves `ClimbPhase` (one clip cycle, 0 to 1) by the climber's vertical speed over the clip's rise per cycle (`ClimbCycleOffset.Z`). So hands and feet don't slide at any speed, the pose holds when the climber stops, and it runs backward going down. Each ladder starts at 0.
- **In place.** The clip climbs, as the mocap did. A Transform (Modify) Bone on `pelvis` adds `ClimbPelvisOffset`: `ClimbStartOffset` moves the clip's start onto the capsule, and `ClimbCycleOffset` takes the rise back out as the phase goes on, so the loop is seamless.
- **Branch:** a Blend Poses by bool on `IsClimbing` after the swim one, before the montage slot, blends in 0.2 s each way.
- **Getting on:** `UpdateClimbing` has no `ClimbingOn` case, so ground locomotion plays while the character moves onto the ladder, for swimmers too.
- **Top exit:** in `ClimbingOff`, `UpdateClimbing` clears `ShouldMove`, so no walk step plays while getting off, even with forward held. The climb blend resets the other branch when it hands back (Reset Child on Activate), so locomotion starts from idle, not from the walk it froze in.
- **Foot IK** is off in custom movement modes: `UpdateSwimming` sets `FootIKAlpha` to 0. Otherwise, near the foot of a ladder its traces find the floor and pull the body down to it while the capsule and camera climb.
- **Nothing new replicates.** Other players' copies read the replicated movement mode and velocity.

The clip is Mixamo's Climbing Ladder (Y Bot, FBX, 30 fps, With Skin), 0.77 s. It was imported turned 180° (Import Rotation yaw 180), since the mocap faces away from its ladder, then retargeted to `SKM_Quinn_Simple` through auto-generated IK Rigs like the swim clips, with the retargeter's Root Motion op off so the pelvis keeps the motion, and root locked. The Mixamo sources aren't kept. `ClimbStartOffset` and `ClimbCycleOffset` were measured from the clip on `SKM_Quinn_Simple`, so a new clip or mesh needs them measured again. Feet land on rungs half a cycle apart, 23.6 cm.

### Debugging

The server logs a `LogRaf` line for each request it turns down, and for anything that stops a character getting on.

## Making a ladder

1. In an actor with Replicates on (a vehicle, an attachment, a room), add the ladder's mesh with no collision. Rungs 23.6 cm apart from the foot up take climbers' feet.
2. Add a box with the `InteractionVolume` preset over the ladder, and a **Raf Ladder** under it.
3. Move the Raf Ladder to the ladder's foot, X pointing out toward the climber, and set **Height** to the landing's height above the foot.
4. In PIE, climb it and check that the character steps off onto the landing.

For a leaning ladder, pitch the Raf Ladder so Z runs up the ladder (`BP_ResearchSub`'s leans back 11.3°). Climbers then get off lower at a landing, by about `TopExitDistance` × sin(lean), so raise **Height** until they clear it.

Aboard a vehicle, the box and meshes need the presets in the Vehicles README; the box's `InteractionVolume` is query-only, so it doesn't weld into the hull. A ladder in an attachment mounted with a Child Actor component works the same way.

## Testing

`BP_GreyboxVehicle` has a 1.5 m shelf in its front left corner with a ladder up its back face. In PIE with Net Mode "Play As Listen Server" and 2 players, in a fresh or saved world:
1. **Getting on:** walk to the ladder and look at it: the prompt says "climb ladder". Back away: about 1.7 m out from the ladder, the prompt goes. Walk back and press Interact. The client's character gets on at once, without a pause, as the host's does: it moves onto the ladder in its standing pose, then takes the climb pose. Both windows show it on the ladder.
2. **Climbing:** hold forward: it climbs, feet stepping onto the rungs, and at the top steps onto the shelf's edge, with no walk step. Let go of forward on the way over: it stops; back returns it to the ladder. No prompt shows while it climbs. The other window sees it climb smoothly, with the same animation.
3. **Stopping:** let go of forward halfway: the pose holds. Hold back: the animation runs backward.
4. **From the top:** on the shelf, look at the ladder, press Interact and hold back right away: it moves onto the ladder, climbs down, and walks off at the floor.
5. **Jump:** get on, climb halfway and press Jump: it drops off, pushed away from the ladder.
6. **Aboard a moving vehicle:** start an engine (see the VehicleParts README) and repeat 1 to 5 in both windows. Climbers stay on the ladder while the vehicle moves and turns, in their own window and in the other, and the animation only plays while they climb.
7. **Late joiner:** with the host on the ladder, a client that joins sees it there.

`BP_ResearchSub` (in `Lvl_WorldGenTest`) has a leaning ladder up through its hatch: climbing out of the top leaves the climber swimming above the hatch, and a swimmer there gets on with Interact and climbs down into the cabin. A swimmer beside the hatch, with its rim in the way, moves only up to the rim and keeps swimming.

With `NetEmulation.PktLag 100` and `p.NetShowCorrections 1`, getting on and off should draw no corrections.

## Not done yet

- **Hands and feet on rungs** without IK. Feet land on 23.6 cm rungs when the climb starts from the floor, not from the top or a jump; hands hold about 5 cm short of the rungs, and reach above a short ladder's top.
- **Clips for getting on and off.** Getting on and the top exit glide. Mixamo's Start Climbing Ladder and Climbing To Top would fit.
- **Saving a climber:** a player saved on a ladder comes back off it, where they were, and drops to the floor.
- **Ladders in generated structures** that exist on each machine separately, which the server can't name to clients.
