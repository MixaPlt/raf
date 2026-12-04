---
paths:
  - "Source/Raf/VehicleParts/**"
  - "Source/Raf/Vehicles/RafVehicle.*"
  - "Source/Raf/Vehicles/RafVehicleSeatComponent.*"
---

# Vehicle parts

- **The user's calls:** attachments are actors, not yet welded into the vehicle, and mounting them during play may come much later. Each part has its own replicated on/off state and health, and works fully until switched off or broken. A part's switch acts on that part directly, never through the vehicle. Links are for remote controls such as helms and panels, which players will rewire, so never wire a control to a part in code.
- **Attachments** are Blueprints based on `ARafVehicleAttachment` (`BP_Thruster`, `BP_DuctedThruster`, and `BP_PodThruster` with its mirrored child `BP_PodThruster_Mirrored` for a vehicle's right side, in `Content/VehicleParts`), holding their parts, meshes and switch. `BP_DuctedThruster` and `BP_PodThruster` have no switch and start on (the user's calls, 2026-12-04), with Default Throttle 0 so an unlinked one doesn't push. A vehicle mounts one with a Child Actor component under the hull, with Set Owner ticked so it stays relevant with the vehicle. They must have no physics collision until welding exists (`ARafVehicleAttachment` warns).
- **A part** (`URafVehiclePartComponent`) is a primitive with no shape, so hull shapes can weld through it later. Its switch (`URafPartSwitchComponent`) acts on the nearest part above it. Of the engine's damage, only point damage the server applies to the hit actor (for an attachment's mesh, the attachment) reaches the part; server code can also call its `ApplyDamage`.
- **Propellers** (`URafPropellerComponent`) spin with the thruster above them, from its replicated thrust, on every machine; nothing about them replicates. Their speed is proportional to the thrust: 150 RPM at full thrust in `BP_DuctedThruster`, and in `BP_PodThruster`, which is tuned like it (the user's calls).
- **The vehicle's `Parts` component** collects the parts on the vehicle and its attached actors each tick before physics; parts don't register or tick themselves. On the server it applies the links and calls `UpdatePart`. On every machine it adds each part's `GetForce` (newtons, ×100 for Unreal units) to that machine's hull, so `GetForce` uses only replicated state or what every machine can work out.
- **Links** connect remote controls to part inputs by part ID: `PartId`, else `<mount>.<component>` (`LeftEngine.Thruster`), or the component's name for a part on the vehicle itself. Renaming a mount or part changes its ID, which links, console commands and saves use. A link's `Scale` multiplies the value, so -1 turns it around. A remote control is a C++ component implementing `IRafVehicleControl` (Blueprints can't), on the vehicle or an attached actor; the vehicle seat does (see Vehicles). A seat or helm that attaches the character first widens `IsPlayerPawn` (see Save).
- **Mounting during play** means spawning on the server, making the vehicle the owner, attaching to a component every machine has, and keeping part IDs unique.
