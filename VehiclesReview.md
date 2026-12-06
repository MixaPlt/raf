# Vehicles system review (2026-12-06)

Scope: `Source/Raf/Vehicles`, `Source/Raf/VehicleParts`, the riding and seat code in `RafCharacterMovementComponent` and `RafCharacter`, and how Save, World and Interaction use vehicles. Key claims checked against the UE 5.8 engine source.

## Status

Fixes landed in [MixaPlt/raf#45](https://github.com/MixaPlt/raf/pull/45) (1, 2, cleanups) [MixaPlt/raf#49](https://github.com/MixaPlt/raf/pull/49) (3, 4) and [MixaPlt/raf#51](https://github.com/MixaPlt/raf/pull/51) (3's slow righting), all tested in two-player PIE. The rest lands as three PRs: 7, then 5, then 6 and 8 together (the user's call, 2026-12-06).

| Point | Status |
|---|---|
| 1. Overlap queries | Fixed: the vehicle and its attachments turn overlap events off at BeginPlay. |
| 2. Parts looked up every tick | Fixed: parts and resolved links are cached until `MarkPartsDirty`. |
| 3. Self-righting | Fixed: `URafVehicleUprightComponent`, and hulls sleep late so it doesn't creep. |
| 4. Broken links | Fixed: they read 0, and `DefaultThrottle` defaults to 0. |
| 5–6 | Open, decided (see Decisions). |
| 7. Movement component split | Open. |
| 8. Docs | Partly fixed: the two stale README lines. Moving per-vehicle details into their own docs is open. |
| Small cleanups | Fixed: all four. `GetNetTag` had nine copies, now one `RafMachineTag` in `Raf.h`. |

## Fix before scaling

### 1. Moving vehicles run overlap queries every frame, on every machine (fixed)

When physics moves the hull, the engine updates overlaps for every component attached under it, attachments included. Each component that has collision and Generate Overlap Events (on by default for meshes and boxes) runs one scene query per collision shape. Nothing aboard needs overlap events: air volumes are found by object queries and interactables by traces.

- The greybox's 10 collidable pieces and its ladder volume all have it on ([RafGreyboxVehicle.cpp:187](Source/Raf/Vehicles/RafGreyboxVehicle.cpp:187)).
- If the second sub's Shell has it on, that's 57 queries a frame for its 57 convex hulls alone.
- **Fix:** turn it off for vehicle and attachment components. Done at BeginPlay rather than in `OnConstruction`, since placed actors don't rerun construction outside the editor. Once no component under the hull has it on, the engine skips the whole update.
- Also keep collision in few meshes, as the research sub's Shell does. Every collidable component moves its physics body each frame too.

Engine path: `FPhysScene_Chaos` sync → `MoveComponent` → `UPrimitiveComponent::UpdateOverlapsImpl`, which visits all attach children; `FBodyInstance::OverlapMulti` queries once per shape.

### 2. Parts, controls and links are looked up again every tick (fixed)

[RafVehiclePartsComponent.cpp:129](Source/Raf/VehicleParts/RafVehiclePartsComponent.cpp:129)

- Every machine walks all attached actors for parts, and the server walks them again for controls. The engine's walk (`AActor::ForEachAttachedActors`) slows down with the square of the component count.
- Each link then searches the parts one by one, and `GetPartId` builds a new name from strings on every call ([RafVehiclePartComponent.cpp:24](Source/Raf/VehicleParts/RafVehiclePartComponent.cpp:24)).
- Cheap at today's size; grows with components, parts and links.
- **Fix:** cache the parts, controls and resolved links. Refresh when an attachment attaches or detaches, when the links change, and after a load. The attachment root's `OnAttachmentChanged` fires both when the server's Child Actor attaches it and when attachment replication arrives on clients, which also covers the reason for searching every tick (BeginPlay runs before the attach).

### 3. The real subs get their self-righting from the test component

`BP_ResearchSub`, `BP_ResearchSub2` and the greybox keep `TestMotion` only for `UprightStrength` ([RafVehicleTestMotionComponent.cpp:26](Source/Raf/Vehicles/RafVehicleTestMotionComponent.cpp:26)).

- Staying upright is gameplay, so it should move out of the test component. Drift and delayed gravity stay there as test tools.
- The subs' tuned values have to be moved by hand.
- **Follow-up (fixed in #51):** righting was slow because hulls fall asleep. Below the engine's default sleep threshold (about 3°/s) a hull sleeps and loses its velocity, so the torque only nudged it a frame at a time, about 5% of the tilt per second. With the hull's Sleep Family on Sensitive (1/20 of the threshold), a sub levels from 30° to within 1° in 6.5 s (PIE, 2026-12-06). `ARafVehicle` sets it (the user's call).

### 4. A broken link runs an engine at its input's default, and `BP_Thruster`'s default is full throttle

- An input reads its default whenever no link wrote to it that tick ([RafVehiclePartComponent.cpp:116](Source/Raf/VehicleParts/RafVehiclePartComponent.cpp:116)), including links whose control or output is missing.
- `DefaultThrottle` defaults to 1 ([RafThrusterComponent.h:45](Source/Raf/VehicleParts/RafThrusterComponent.h:45)), and `BP_Thruster` keeps that value.
- Harmless today: the helm can't disappear. A real problem once controls can break off or players rewire links. The only signal is one warning on the first tick.

## Approach changes worth making

### 5. Seats aren't predicted; ladders already show how

- The seat reaches the movement component through replicated state, outside moves ([RafVehicleSeatUserComponent.cpp:103](Source/Raf/Vehicles/RafVehicleSeatUserComponent.cpp:103)), so the server and the client enter `Seated` on different moves.
- Besides the documented round-trip delay, a client with lag gets position corrections when it sits down and stands up.
- Ladders send the request inside the move, and the server's correction carries the result back ([RafCharacterMovementComponent.cpp:792](Source/Raf/RafCharacterMovementComponent.cpp:792)). Seats on that path would sit instantly with no corrections.
- The seat's input could then travel inside the moves as acceleration, like climbing input, removing the seat user component's tick, reliable RPC and 0.1 steps. The engine caps input length at 1, so forward plus turn would read 0.7 each unless that cap is lifted while seated.

### 6. Vehicles and attachments use the engine's default network settings

[RafVehicle.cpp:26](Source/Raf/Vehicles/RafVehicle.cpp:26), [RafVehicleAttachment.cpp:6](Source/Raf/VehicleParts/RafVehicleAttachment.cpp:6): up to 100 Hz, and only within 150 m. Megastructures already set their own.

- Beyond 150 m a client destroys its copy of a vehicle (`UActorChannel::CleanUp`), while terrain shows out to 500 m.
- Attachments rarely change, so they could update much less often.
- A rider near the 150 m edge can still be replicated after its vehicle isn't; that client can't find the rider's base. Bigger vehicles make this more likely. Tie a rider's relevancy to its vehicle, or give vehicles a longer range than characters.

### 7. One movement component holds four systems

[RafCharacterMovementComponent.cpp](Source/Raf/RafCharacterMovementComponent.cpp) is 898 lines of riding, seats, climbing and water, outside all four systems' folders. Split it into one .cpp per system, each in its system's folder: same class, same behaviour, and each rules file's paths match its code.

### 8. The docs will grow with every vehicle (stale lines fixed)

- [README.md:154](Source/Raf/Vehicles/README.md:154) says `Up` drives nothing and the sub has no vertical thrusters, against the component tree above it, the rules file and Testing.
- The Files table's greybox row leaves out its two ducted thrusters.
- About a fifth of the README describes individual subs, and so does a 264-word bullet in the always-loaded rules file ([Vehicles.md:24](.claude/rules/Vehicles.md:24)). Move them to one doc per vehicle, as `VehicleStyle.md` already is.

## Small cleanups (fixed)

- `URafVehicleSeatUserComponent` ticks on every machine while its character is seated, but only the owner sends input ([RafVehicleSeatUserComponent.cpp:95](Source/Raf/Vehicles/RafVehicleSeatUserComponent.cpp:95)). Tick only where locally controlled.
- `URafVehiclePassengerComponent` ticks for every character on every machine to fire `OnVehicleChanged` ([RafVehiclePassengerComponent.cpp:29](Source/Raf/Vehicles/RafVehiclePassengerComponent.cpp:29)); nothing in C++ or the assets listens to it yet.
- Repeated helpers:
  - three ways to find a part's vehicle, two repeating `ARafVehicle::FindVehicleOf`;
  - three walks up to the nearest part or thruster (switch, propeller, damage);
  - `GetNetTag`, copied in nine files across the project; one helper in `Raf.h` would replace them.
- `ARafGreyboxVehicle::Pieces` is filled but never read ([RafGreyboxVehicle.h:69](Source/Raf/Vehicles/RafGreyboxVehicle.h:69)).

## Keep

- Riding by movement base, which gets prediction for free.
- Seats as a movement mode rather than possession.
- Forces from replicated state applied on every machine, with Predictive Interpolation.
- The split collision with its play-start warnings.
- Saving riders relative to their vehicle.

The crewmate gap the rules file already lists is still the first riding fix before gameplay depends on riding.

## Not verified

Unreal MCP wasn't connected during the review, so which Blueprint components had Generate Overlap Events on was unchecked; the fix turns it off for all of them anyway. Nothing was profiled: costs come from engine source, not measurements.

## Decisions (the user's calls, 2026-12-06)

1. **Self-righting (3):** its own component, which vehicles opt into. The three subs' tuned values move to it.
2. **Broken links (4):** an input with a broken link reads 0, and `DefaultThrottle` defaults to 0. Check every vehicle for thrusters that rely on the old default of 1 first.
3. **Seats (5):** predicted like ladders, with seat input inside the moves at full strength for forward and turn together. After the split (7).
4. **Visibility (6):** vehicles keep the 150 m range. Riders stay relevant while their vehicle is, and attachments update less often.
