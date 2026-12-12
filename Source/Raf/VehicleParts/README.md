# Vehicle parts

Parts that vehicles carry, such as engines and thrusters, built as attachment Blueprints that mount on a vehicle. Each part works on its own (the user's calls):
- It has its own on/off state and health.
- Its own switch turns it on and off.
- It stops working when it's switched off or broken, and works fully until then.

It works for a listen server and its clients.

## Files

| File | What it is |
|---|---|
| `RafVehicleAttachment` | Abstract base actor for attachment Blueprints such as `BP_Thruster`, which mount on a vehicle with a Child Actor component. |
| `RafVehiclePartComponent` | Abstract base for parts: ID, on/off state, health and damage, inputs, and the force a part applies. A primitive with no shape of its own. |
| `RafThrusterComponent` | Part that pushes the vehicle along its own +X axis while it's on and not broken. |
| `RafPartSwitchComponent` | A part's own switch: an interactable that switches the part above it on and off directly. |
| `RafPropellerComponent` | Propeller mesh that spins with the thruster above it. Cosmetic, on every machine. |
| `RafVehiclePartsComponent` | Lives on every `ARafVehicle` as `Parts`. Finds the parts on the vehicle and its attachments, updates them on the server and applies their forces on every machine. Also holds the links for remote controls (`FRafVehicleLink`). |
| `RafVehicleControl` | `IRafVehicleControl`: a remote control with outputs that links read. Vehicle seats implement it (`Source/Raf/Vehicles/README.md`); control panels will, in C++ components (see "Links"). |
| `RafVehiclePartsDebug.cpp` | Console commands `raf.VehicleParts.Damage` and `raf.VehicleParts.List`. Not in shipping builds. |

## How it works

### Attachments and mounts

```
BP_TestVehicle (ARafVehicle)
├─ Hull
│  ├─ LeftEngine     Child Actor component: class BP_Thruster, Set Owner on
│  └─ RightEngine    Child Actor component: class BP_Thruster, Set Owner on
└─ Parts

BP_Thruster (ARafVehicleAttachment, Content/VehicleParts)
└─ Thruster          Raf Thruster (root): pushes along its +X axis
   ├─ Mesh           engine cube, VehiclePassenger: what players see, stand on and aim at
   ├─ Nozzle         engine cone on the back, wide end out, VehiclePassenger
   ├─ Switch         Raf Part Switch: "start engine" / "stop engine"
   └─ ThrustDirection Arrow, editor only: points the way the thruster pushes the vehicle

BP_DuctedThruster (ARafVehicleAttachment, Content/VehicleParts)
└─ Thruster          Raf Thruster (root), Can Reverse and Is On on, Default Throttle 0. No switch: always on (the user's call)
   ├─ Mesh           SM_DuctedThruster: duct, motor pod and its three arms, VehiclePassenger
   ├─ Rotor          Raf Propeller: SM_DuctedThruster_Rotor, spins with the thrust, VehiclePassenger
   └─ ThrustDirection Arrow, editor only

BP_PodThruster (ARafVehicleAttachment, Content/VehicleParts)
└─ Thruster          Raf Thruster (root), Can Reverse and Is On on, Default Throttle 0. No switch: always on (the user's call)
   ├─ Mesh           SM_PodThruster: pod, bracket and lettering, VehiclePassenger
   ├─ Rotor          Raf Propeller: SM_PodThruster_Rotor, spins with the thrust, NoCollision inside the pod's hulls
   └─ ThrustDirection Arrow, editor only

BP_PodThruster_Mirrored (child of BP_PodThruster, Content/VehicleParts)
└─ Mesh              SM_PodThruster_Mirrored in place of SM_PodThruster; the rest is inherited
```

The ducted thruster's meshes and materials are in `Content/VehicleParts/DuctedThruster/`, the pod thruster's in `Content/VehicleParts/PodThruster/`, and the models' sources in `SourceArt/VehicleParts/DuctedThruster/` and `PodThruster/`. The ducted thruster's body is built and baked by `SM_DuctedThruster.blend`'s `build_ducted_thruster.py` and `bake_ducted_thruster.py`: the duct's grooves and the screws sunk into it are in `T_DuctedThruster_N`, on UV channel 0. Its materials are instances of the second sub's `M_ResearchSub2` (`Source/Raf/Vehicles/PixelGrainWear.md`): `MI_DuctedThruster_Yellow` for the duct and cable, `_Black` for the bore, pod and arms, `_Steel` for the feet, screws and junction box, and `_Rotor`, black with a flat normal map, for the rotor. The pod thruster has no normal map: its `MI_PodThruster_Yellow`, `_Black` and `_Steel` are instances of the same material with a flat one. All of them wear as the sub does, `Grain` 0.5 and `Grime` 0.2 (the user's call, 2026-12-05). The `M_Thruster_*` materials are unused. The pod thruster's lettering is set in Roboto Bold, copied from Unreal Engine with its Apache License 2.0 into `SourceArt/Fonts/`.

`BP_PodThruster`'s bracket goes against the hull on its +Y side, for a vehicle's left side. `BP_PodThruster_Mirrored`, for the right, is a child Blueprint that only swaps in the mirrored body, so both sides share their tuning. Both keep the same rotor: a Raf Propeller turns the same way on either side, so a mirrored rotor would push water forwards.

The unused `M_Thruster_*` materials share `MF_PartWear` (`Content/VehicleParts/Materials/`), which adds rust and grime from Poly Haven's CC0 Rusty Metal Sheet textures by Amal Kumar (sources in `SourceArt/VehicleParts/Textures/`), tiled twice per metre on the meshes' box UVs. Each material feeds it its `Param` colour and the parameters `Metallic`, `Roughness`, `Rust` (0 clean, 1 every stain in the texture) and `Grime` (how much the texture mottles the clean surface). A new part material is an instance of `M_ResearchSub2` instead.

- **An attachment is an actor (the user's call),** a Blueprint based on `RafVehicleAttachment`, holding its parts, meshes and switch. Each attachment type gets one Blueprint, which any vehicle can mount.
- **A mount is a Child Actor component** under the vehicle's hull. Set its Child Actor Class to the attachment and tick **Set Owner**.
  - The server spawns the attachment at the mount. It replicates, so clients get it on the same mount without spawning their own.
  - Set Owner makes the vehicle the attachment's owner, so network relevancy follows the vehicle.
  - The editor shows the attachment at the mount.
- **The attachment follows the vehicle** through attachment replication; its own movement doesn't replicate.
- **Players walk on attachments** as they do on the vehicle: the meshes use `VehiclePassenger`, and a character standing on one is based on the vehicle's hull.

### Welding (not yet)

Attachments aren't welded into the vehicle's physics body (the user's call), so they add no shape or mass to it. Until they are:
- **No physics collision on attachments.** Keep every primitive in an attachment on `VehiclePassenger` or `NoCollision`. Physics collision would be a separate body that moves with the vehicle and pushes against it, and `RafVehicleAttachment` logs a warning about it at play start.
- **Their parts still push the vehicle.** Forces don't need welding (see "How the vehicle gets forces").

To add welding later:
- **The attachment's root must be a primitive, attached to a primitive.** A part component is a primitive with no shape, so it can be the root, and hull shapes under the part can weld through it. Keep `URafVehiclePartComponent` a primitive for that. A Child Actor component isn't a primitive, and welding only walks up through primitives, so the root has to attach to the hull itself or to a primitive mount with no shape.
- **Weld on the server and again on each client.** On the server, weld when attaching (`bWeldSimulatedBodies`). On clients, `AActor::OnRep_AttachmentReplication` re-attaches with `KeepRelativeTransform`, which doesn't weld, so the attachment has to weld itself there.
- **Then add hull shapes.** `VehicleHull` shapes go in the attachment under its root, and `ARafVehicle`'s weld warning should check attached actors too.

### Spawning attachments during play (not yet)

Mounting attachments during play may come in the far future (the user's call), so don't rule it out: attachments being actors and parts being collected keep it open. Nothing spawns attachments during play yet. Whatever does later, such as players mounting parts or a debug tool, has to follow these rules for the attachment to reach every player:
- **Spawn it on the server.** An attachment that a client spawns exists only on that client. A player's request to mount one goes to the server, which spawns it.
- **Make the vehicle its owner,** with the spawn parameters' Owner, as Set Owner does on mounts. An actor owned by the actor it's attached to stays relevant exactly as long as that actor does. Without an owner, the attachment uses its own net cull distance (150 m by default), so distant players could see the vehicle without it.
- **Tell the vehicle:** call its `Parts` component's `MarkPartsDirty` on the server after attaching or detaching. Clients do it themselves when the attachment replicates.
- **Attach it to a component that every machine has:** `Hull`, or a component from the vehicle's C++ class or Blueprint.
  - A component added during play, including a Child Actor component, can't be referenced over the network unless it replicates itself.
  - Clients then attach the attachment to the vehicle's root instead, with the offset meant for the other component, so it shows up in the wrong place.
- **Keep part IDs unique.** A part's default ID is named after the component its attachment is attached to, so two thrusters attached straight to `Hull` are both `Hull.Thruster`:
  - Links and console commands find only the first one.
  - The server checks for duplicate IDs only on the vehicle's first tick.
  - `Part Id` doesn't replicate, so setting it on a spawned attachment gives the server and clients different IDs.

  Mount points built into the vehicle Blueprint avoid this. Placing attachments anywhere will need IDs that the server assigns and replicates.

The attachment's movement replication can stay off: attachment replication still sends the component it's attached to and its relative transform. The vehicle's `Parts` component finds it on its next tick after `MarkPartsDirty`.

### Parts

- **On/off:** each part has a replicated `Is On` state; set the starting state in the Blueprint. `OnSwitched` fires on every machine.
- **Its own switch:** a Raf Part Switch attached under the part, or under one of its meshes, switches the nearest part above it on and off, on the server.
  - Under Interaction's coverage rule it covers the part's meshes, so players aim at the part itself.
  - Its prompt follows the part's state.
  - It never goes through the vehicle or its links (the user's call).
- **Health and damage:** parts start at `Max Health` and stop working at 0.
  - Point damage that hits a part's pieces, for example from `UGameplayStatics::ApplyPointDamage`, goes to that part when the server applies it to the actor that was hit (for an attachment's mesh, the attachment, not the vehicle). Each part listens to its own actor's `OnTakePointDamage`, on the server only, and takes the hits whose nearest part above the hit component is itself. Other kinds of damage, such as `UGameplayStatics::ApplyDamage` or radial damage, don't reach parts.
  - The part's own `ApplyDamage` changes its health directly on the server; a negative amount repairs.
  - A part breaking, or working again, logs a `LogRaf` line.
- **Saving:** `bIsOn`, `Health`, a thruster's `ThrustFraction` and the vehicle's `Links` are SaveGame fields, so they're saved with the vehicle (`Source/Raf/Save`). An attachment's state is saved under its mount, as `<mount>.<component>` like part IDs. After a load, the server broadcasts `OnSwitched`, `OnHealthChanged` and `OnThrustChanged`, as clients' RepNotifies do, and the Parts component checks the links again on its next tick.
- **IDs:** links and console commands find parts by ID.
  - The ID is the part's `Part Id`.
  - When that's empty, a part in an attachment is named `<mount>.<component>`, such as `LeftEngine.Thruster`, and a part directly on the vehicle uses its component name.
  - IDs must be unique within the vehicle; the server warns about duplicates.

### How the vehicle gets forces

The vehicle asks its parts for forces, and parts don't tick on their own. Its `Parts` component finds the parts on the vehicle and on every actor attached to it, recursively, so neither parts nor mounted attachments register with it. It keeps them, with each link's control and part, until something calls `MarkPartsDirty`: its first tick, a load, or on a client an attachment's attachment replicating. Every tick before physics, it:
1. finds the parts again if they're marked dirty
2. on the server only: resets the parts' inputs, applies the links and calls `UpdatePart`, which advances each part's replicated state, such as a thruster's thrust
3. on every machine: asks each part for its force with `GetForce`, in newtons, and adds it to the hull at the part's world position with `AddForceAtLocation`, converting to Unreal's force units (×100)

`GetForce` uses only replicated state, or what every machine can work out, so each client pushes its own copy of the hull the way the server pushes the real one. Physics replication then has little left to correct (see "Networking" in `Source/Raf/Vehicles/README.md`). Attachments never push the vehicle themselves, and forces don't need welding.

### Links

Links (`FRafVehicleLink`, in the vehicle's `Parts` component) connect a remote control's output to a part's input by ID, for example `Helm.Forward → LeftEngine.Thruster.Throttle`. That's how players will wire control panels and helms to parts (the user's call), so never wire a remote control to a part in code. A vehicle seat with a `Control Id` is the first control: its outputs `Forward`, `Right` and `Up` follow the occupant's input.
- A remote control is a C++ component that implements `IRafVehicleControl` (Blueprints can't implement it), on the vehicle or on an actor attached to it. The `Parts` component looks for controls only there, so links to a control anywhere else only log that the vehicle doesn't have it.
- An input with no link reads its default. A link whose control or output is missing reads 0, so it stops what it drives.
- A link's `Scale` multiplies the value on the way: -1 turns it around, so `Helm.Right` can drive the left and right engines in opposite directions.
- Values from several links into one input add up, clamped to the input's range.
- Code that changes `Links` during play calls `MarkPartsDirty`.
- On its first tick, the server warns about duplicate IDs and about links to unknown controls, outputs, parts or inputs.

### Thrusters

- **When it works:** while it's on and not broken.
- **Thrust:** ramps towards `Throttle` over `Spool Time`. It pushes along the thruster's +X axis with up to `Max Thrust` newtons, so point its X axis the way it should push the vehicle.
- **`Throttle` input:** reads `Default Throttle` (0 unless set) until a link drives it. The range is 0 to 1, or -1 to 1 with `Can Reverse`.
- **Replication:** `Thrust Fraction` replicates. Every machine pushes the hull with it, and `On Thrust Changed` is the place for exhaust and sound.
- **Propellers:** a Raf Propeller under a thruster spins about its X axis at `Max Speed` times the thrust fraction, backwards when the thrust is negative. `BP_DuctedThruster`'s and `BP_PodThruster`'s reach 150 RPM (the user's calls). At 60 fps the ducted thruster's 5 blades strobe above about 360 RPM, and the pod thruster's 10 above about 180. Every machine reads the replicated thrust each frame, so it follows the spool time and late joiners see it spin. Its angle isn't synced, and it skips turning while unseen. Positive thrust turns +Z towards -Y, so blades are modelled to push water backwards that way.

### Who runs what

| Where | What happens |
|---|---|
| Server | Child Actor components spawn the attachments. Flipping a switch goes through Interaction's `ServerInteract` and sets its part's `Is On`. The Parts component applies the links and updates the parts. Damage changes health. |
| Every machine | Attachments replicate, and so do their parts' on/off state, health and thrust. The Parts component pushes that machine's copy of the hull with the parts' forces. `OnSwitched`, `OnHealthChanged` and `OnThrustChanged` fire on every machine. |

## Making an attachment

1. Create a Blueprint based on **RafVehicleAttachment** in `Content/VehicleParts/`.
2. Add a part component, for example **Raf Thruster**, and make it the root. Rotate parts so their X axis points the way they act.
3. Under it, add:
   - the meshes players see and stand on, with the `VehiclePassenger` preset
   - a **Raf Part Switch**, with its prompts. A part without one needs `Is On` ticked
   - for a thruster, optionally a **Raf Propeller** with the propeller's axis on its X axis
   - optionally an **Arrow** component along the part's X axis, so the editor shows which way the part acts. Arrows are hidden in game and have no collision.
4. Set the part's tunables: `Max Health` and `Is On`, and for thrusters `Max Thrust`, `Spool Time`, `Can Reverse` and `Default Throttle`.
5. In the vehicle Blueprint, add a **Child Actor** component under `Hull` where the attachment goes. Set **Child Actor Class** to the attachment and tick **Set Owner**. The component's name becomes the first half of the attachment's part IDs.

New part types subclass `URafVehiclePartComponent` in C++ and override:
- `GetInputs`, to list their inputs
- `UpdatePart`, which runs on the server and advances the part's replicated state
- `GetForce`, which runs on every machine and returns the force for that state. Build it from replicated properties, or from what every machine can work out, like the vehicle's velocity for a fin. Anything only the server knows makes clients push their hulls differently, and replication has to correct it.

Mark the new part's replicated state `SaveGame` so it's saved with the vehicle, and override `OnRafLoaded_Implementation` (calling Super) to broadcast its change events after a load.

**Effects read the state as well as its events.** A client that joins while a part's state still equals its Blueprint default never gets a RepNotify for it, so `OnSwitched`, `OnHealthChanged` and `OnThrustChanged` don't fire there, and the host has nothing to react to until something changes. Exhaust, lights and sound should read the current state at BeginPlay (`IsOn`, `GetHealth`, `GetThrustFraction`), then follow the events.

## Testing

`BP_TestVehicle` (`Content/Vehicles`) mounts four `BP_Thruster` attachments inside its room near the back corners, on Child Actor components: `LeftEngine` and `RightEngine` push forward, `UpEngine` pushes up on the left and `UpEngine1` pushes down on the right. `LeftSideEngine` and `RightSideEngine` mount a `BP_DuctedThruster` each outside the side walls, mount cylinder against the wall, pushing forward. Its test motion component only keeps it level, so only the engines move it. Its links carry the helm's outputs to every engine's `Throttle`: `Forward` to the four that push forward, `Right` to the side engines (the right one with `Scale` -1), and `Up` to `UpEngine` and, with `Scale` -1, `UpEngine1`. So a started engine idles until someone steers from the helm (`Source/Raf/Vehicles/README.md`).
- **Engines:** look at an engine inside the room and the prompt reads "start engine". The side engines have no switch and are always on. Start the inside ones, take the helm and hold forward: either forward engine alone pushes the vehicle forward and turns it; both together push it straight. Up and down run one vertical engine each, which tips the vehicle while it runs; the self-righting levels it again. Only the side engines reverse, so backward and turning use them.
- **Propellers:** a side engine's propeller spins up over a second while forward is held at the helm and down when it's released, on every machine. To see it reverse, hold back.
- **Pod thrusters:** `BP_ResearchSub` mounts `BP_PodThruster` and `BP_PodThruster_Mirrored` as `LeftEngine` and `RightEngine`, each bracket on its pylon's pad. From the pilot's seat, with nothing to start (`Source/Raf/Vehicles/README.md`), the sub moves and turns, and the propellers spin, as they did with ducted thrusters.
- **Debug drawing:** `raf.VehicleParts.Debug 1` draws, from that machine's state:
  - each part's ID, on/off state, health and thrust
  - an arrow showing which way each thruster pushes
  - the hull's mass
- **Damage:** `raf.VehicleParts.Damage <PartId> <Amount>` damages parts on the server; a negative amount repairs. From a client window, use for example `raf.Debug.ExecOn 0 raf.VehicleParts.Damage LeftEngine.Thruster 100`.
- **Listing:** `raf.VehicleParts.List` lists parts, controls and links.

## Not done yet

- **Welding attachments** into the vehicle's body (see "Welding (not yet)").
- **Control panels,** and **players rewiring links.**
- **Fins and turrets,** and part outputs such as gauges.
- **Repair by players,** and **collision damage.**
- **Mounting attachments during play,** and **attachments breaking off.** Attachments are actors and the vehicle finds its parts again on `MarkPartsDirty`, so these mainly need the gameplay for spawning, attaching and detaching, following "Spawning attachments during play". Placing attachments anywhere also needs IDs that the server assigns and replicates.
- **Async physics:** parts update in the game-thread tick. If the project turns on async physics, they should move to the async physics tick.
