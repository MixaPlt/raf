---
paths:
  - "Source/Raf/Vehicles/**"
  - "Source/Raf/RafCharacterMovementComponent.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/VehicleParts/RafVehicleAttachment.*"
  - "Source/Raf/VehicleParts/RafVehiclePartsComponent.*"
  - "Source/Raf/Save/RafSaveSubsystem.cpp"
  - "Config/DefaultEngine.ini"
---

# Vehicles

- **The user's calls:** impact inertia, gravity aligned to the vehicle's tilt and more multiplayer smoothing (Physics Prediction, async physics, resimulation) are deferred. For passengers, the idea is to place simulated proxies relative to the vehicle, and `ReplicatedBasedMovement` already covers much of it.
- **Collision is split** (presets in `Config/DefaultEngine.ini`). The simulated hull is `VehicleHull`, which ignores pawns, Visibility, Camera and Interaction, so characters (keep them object type Pawn) never touch or push it. What characters and traces hit (floors, walls, doors, interactables' meshes) is query-only `VehiclePassenger`; Interact-only boxes are `InteractionVolume`, extra hull shapes `VehicleHull`, an air volume's shapes `AirVolume`, the rest `NoCollision`. Hull shapes weld only up through primitives: a scene component or passenger mesh in between stops the weld (`ARafVehicle` warns).
- **Hull:** a `UStaticMeshComponent` using only its mesh's simple collision (complex-as-simple can't simulate). Subclasses swap its class with `SetDefaultSubobjectClass<T>(ARafVehicle::HullComponentName)`, so `GetHull()` returns a `UPrimitiveComponent*`.
- **Riding follows the movement base:** a character rides while its base is part of a vehicle (a deck, the roof, an attachment's mesh, a riding crewmate). Starting to swim ends it, so with a world generator the roof, which is in water, carries nobody. `URafCharacterMovementComponent` re-bases riders on the hull and keeps them based in the air up to the vehicle's `PassengerStayBasedInAirHeight`. The base is part of predicted movement, so client and server switch on the same move. `ARafCharacter::BaseChange` applies the riding settings for every role, and `IsBasedOnActor` keeps attachments from snagging riders (`bBasedMovementIgnorePhysicsBase` does nothing in 5.8).
- **A new pawn** rides if it derives from `ARafCharacter`, or if its C++ constructor swaps in `URafCharacterMovementComponent` and it copies `ARafCharacter`'s `BaseChange`, `IsBasedOnActor` and `PreReplication` and adds a `URafVehiclePassengerComponent`. Don't move character ticks to `TG_PostPhysics`: movement already follows a simulated base in its own post-physics tick.
- **Gameplay that depends on riding** asks `URafVehiclePassengerComponent` (`GetVehicle`, `OnVehicleChanged`). Before keying state on it, fix the gap where a crewmate below a character in the air ends its riding until it lands.
- **Removing something characters stand on** lets its riders go first, as `ARafVehicle::EndPlay` does (the engine never clears a base that's gone), and never from inside a rider's movement callbacks.
- **Networking:** the hull's physics state replicates (Predictive Interpolation). Keep `p.Resim.RewindBeforeAdvance=0` in `Config/DefaultEngine.ini` while Physics Prediction is off, or clients never apply it. Riding replicates only through each character's base. Boarding or leaving a moving vehicle under latency costs a correction of about hull speed × round trip.
- **Test vehicle:** `BP_GreyboxVehicle` (`Content/Vehicles`, in `Lvl_ThirdPerson` and `Lvl_WorldGenTest`), the submarine's prototype, is a floating room (`ARafGreyboxVehicle`, built from `/Engine/BasicShapes/Cube`) with two forward and two vertical `BP_Thruster`s, and a `BP_DuctedThruster` outside each side wall. In a fresh world it sits still until a player starts a thruster with Interact. Its sliding back door is the test interactable, and a ladder up to a shelf in the front left corner the test ladder (Climbing). `BP_ResearchSub` (next to it in `Lvl_WorldGenTest`) is the first real sub: a hidden convex hull mesh, a visible `Shell` with complex-as-simple passenger collision, the window and two projector lamps as separate meshes, a convex air mesh, a ladder players climb out through the hatch, and two `BP_DuctedThruster`s.
- **Gaps:** physics props, drops, ragdolls and projectiles aboard hit the hull; how drops behave aboard is deferred (the user's call). No AI navigation on vehicles, and no helm.
