---
paths:
  - "Source/Raf/Climbing/**"
  - "Source/Raf/RafCharacterMovementComponent.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Interaction/RafInteractable.h"
  - "Source/Raf/Interaction/RafInteractorComponent.*"
  - "Source/Raf/Vehicles/RafGreyboxVehicle.*"
---

# Climbing

- **The user's calls (2026-12-02):** getting on a ladder is an interaction. Forward climbs up and back climbs down, wherever the camera looks; sideways does nothing. Players get off past the top, gliding onto the landing (never jumping there), moving only while they push forward, so they never lose control (2026-12-03), at the foot onto the floor, or with Jump, which pushes them a little away. A climber sees no ladder prompt or outline at all. The test ladder is built into `ARafGreyboxVehicle` in C++, up to a shelf. Climbers play Mixamo's Climbing Ladder, driven by the climb: it holds when they stop and runs backward going down, and climbing is about twice the clip's own pace. No walk step plays while getting off at the top (2026-12-03); no clip for getting on for now. No debug drawing (2026-12-03). Climbing starts only once the character reaches the ladder; anything in the way stops it there, off the ladder (2026-12-04). Ladders show their prompt only within two capsule widths of them, in front or behind (2026-12-04).
- **A ladder** is a `URafLadderComponent` (an interactable) at the ladder's foot, X out toward the climber and Z up, usually under an `InteractionVolume` box over rungs with no collision. Its actor replicates, so the server and clients can name it.
- **Climbing** is `MOVE_Custom` with `ERafCustomMovementMode::ClimbingOn` onto the ladder, `Climbing` along it, then `ClimbingOff` onto the landing, in `URafCharacterMovementComponent`. Each move works its path out from the ladder's current place, never toward a fixed world point, so it follows a vehicle. No root motion sources, which aim at world points, and no `MOVE_Flying`, which drops the base.
- **Everything is predicted:** the press calls the ladder's `InteractLocally`, the next move gets on and carries the ladder in its move data, the server gets on in the same move after checking reach, and corrections carry the server's ladder back. Ladder state changes only inside moves (`UpdateCharacterStateBeforeMovement`, the `Phys` functions), never from an RPC.
- **Animation:** `ABP_Unarmed` plays `MM_Ladder_Climb` in `Climbing`, its phase moved by vertical speed over the clip's rise per cycle, and a pelvis offset takes the clip's rise back out. The offsets were measured on `SKM_Quinn_Simple`, so a new clip or mesh needs them measured again. Foot IK is off in custom movement modes (`FootIKAlpha`), or its traces pull a climber's body down to the floor near the foot. A new custom mode that keeps feet on the ground would need its own rule there.
- **Engine behaviour to keep in mind:** entering a custom mode clears the base, so climbing sets it again (and `SetBase` swaps vehicle parts for the hull, so compare with the hull). The move clears the jump press before its physics, so Jump is handled in `UpdateCharacterStateBeforeMovement`. Simulated proxies run `PhysCustom` too (through `MoveSmooth`), without a ladder, so they move by the replicated velocity, which climbing moves set to the real motion.
