---
paths:
  - "Source/Raf/Water/**"
  - "Source/Raf/RafCharacterMovementComponent.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Vehicles/RafTestVehicle.*"
  - "Source/Raf/Outposts/RafOutpostModule.*"
  - "Source/Raf/World/RafWorldGenerator.*"
  - "Source/Raf/Save/RafSaveSubsystem.cpp"
  - "Config/DefaultEngine.ini"
---

# Water

- **The user's calls:**
  - No sea surface: players can't reach it (2026-11-18).
  - Air volumes are submarine segments, of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside (2026-11-18).
  - Air volumes are for more than swimming: other features will use them (2026-11-24).
  - Flooding (segments that fill with water, so players inside must swim) comes later, and must fit without redoing this (2026-11-24).
  - Openings: there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends (2026-11-24).
  - Swimmers go where the camera looks (2026-11-18), move up and down with Jump and Crouch (2026-11-24), stop within about a meter when they let go (2026-11-24), and hang still when idle (2026-11-18). Nothing for now outside a moving submarine (2026-11-18).
  - Drops behave in water as in air for now (2026-11-24).
  - `IsInWater` answers only yes or no. A feature that needs more gets a function of its own (2026-11-24).
  - Swim clips are Mixamo's Treading Water and Swimming (2026-11-25). Swimmers tilt toward the swim direction: flat forward, pitched with the movement, upright when hovering (2026-11-25).
- **Ask `URafWaterSubsystem`:** `IsInWater(Point)` and `FindAirVolumeAt(Point)`, with the point that matters to the feature: the capsule's center for movement, the eyes for breath, the camera for the look. Don't use physics volumes, overlap events or the `AirVolume` channel directly. Object queries for all object types (`AllObjects`, `AllDynamicObjects`, radial damage) find air shapes too, so name the types.
- **Air is declared:** a Raf Air Volume (`URafAirVolumeComponent`) with shapes under it that use the `AirVolume` preset (`ECC_GameTraceChannel2`, `RafObjectChannel_AirVolume`). One per space that doors can close off; each outpost module has its own. Shapes reach the outside of the walls, and neighbours touch or overlap. In a level with a world generator, an inside without one is full of water.
- **Names:** a volume's component name will key its saved state.
- **Swimming** is the engine's `MOVE_Swimming`. `URafCharacterMovementComponent::GetPhysicsVolume` returns `ARafWaterPhysicsVolume` while the capsule's center is in water, and each move on the server and the owning client starts a walking or falling character in water swimming. Buoyancy 1 and Can Swim are requirements.
- **Swim animation** is a branch of `ABP_Unarmed` on `IsSwimming`, fed only by the movement mode and velocity, so it needs no replication (the README's Animation).
- **Flooding isn't built.** A volume's water goes in `HasAirAt`, and a swimmer's surface in `ImmersionDepth` (the README's Flooding).
- **On an outpost:** modules are dormant, so a volume's replicated state, such as flooding, reaches clients only after Force Net Update on the module (see Outposts).
