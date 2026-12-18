---
paths:
  - "Source/Raf/Interaction/**"
  - "Source/Raf/Climbing/RafLadderComponent.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Inventory/RafItemDrop.*"
  - "Source/Raf/Inventory/RafInventoryDebug.cpp"
  - "Source/Raf/VehicleParts/RafPartSwitchComponent.*"
  - "Source/Raf/Vehicles/RafVehicleSeatComponent.*"
  - "Source/Raf/Vehicles/RafVehicleSeatUserComponent.*"
  - "Source/Raf/Vehicles/RafTestVehicle.*"
  - "Source/Raf/Grabbing/RafGrabbableComponent.*"
  - "Source/Raf/Grabbing/RafGrabberComponent.*"
  - "Config/DefaultEngine.ini"
---

# Interaction

- **The user's calls:** the trace runs from the pawn's eyes along the camera direction, about 60 cm above the screen center in third person. Doors open and close in 0.6 s, easing in and out, the test vehicle's included (2026-12-08).
- **Moving parts** such as doors are a `URafToggleMoverComponent` beside the toggle, not graphs or timers: every machine moves the listed components from the toggle's replicated state, ticking only while they move, and a state set in the frame it begins play (a load) jumps there. Never on a part welded into a vehicle's hull (`VehicleHull`): every step re-welds it and recomputes the hull's mass. Doors aboard are `VehiclePassenger`, which doesn't weld.
- **Interface:** Blueprints implement `IRafInteractable`, so call it through the `Execute_` functions and check `Implements<URafInteractable>()`; never cast.
- **Components:** an interactable is usually a `URafInteractableComponent` under a mesh that blocks Interaction (aboard, a `VehiclePassenger` mesh: the hull ignores the channel). It covers the component it's attached to and everything under it, and the one attached closest to a hit wins. Actors and primitives can implement the interface too.
- **One input each (the user's call, 2026-12-18):** a prompt takes Interact or Grab (`FRafInteractionPrompt::Input`), and `Interact(Input)` acts only on a prompt for the pressed input. The HUD prompt shows that input's key (**Interact Action**, **Grab Action**).
- **Authority:** `URafInteractorComponent` traces only on the local player's machine, where `CanInteract` and `GetInteractionPrompt` also run, so they read only replicated state. An empty prompt hides an interactable: no prompt, outline or interaction. Create interactables in constructors or the Components panel, on actors with Replicates on (Blueprints default to off).
- **Predicted interactions:** `InteractLocally` runs on the press, on the local player's machine; returning true keeps the press off the server's `Interact`. Only for interactions that change the character's movement, which travel in its moves (ladders); everything else goes through `ServerInteract`.
- **Focus override:** `URafInteractorComponent::SetFocusOverride` keeps the focus on one interactable whatever the player looks at, as a vehicle seat does for its occupant, so Interact stands up. `AddIgnoredActor` lets the trace pass through an actor, as the grabber does for a held item.
- **Collision presets:** the `Interaction` channel (`ECC_GameTraceChannel1`, `RafTraceChannel_Interaction`) defaults to Block, and solid geometry blocks it, as it does Visibility. Pawn capsules, spectators, triggers, overlap presets, invisible walls, UI and air volumes ignore it; `InteractionVolume` blocks only it. A new preset needs an Interaction response (or it blocks), and blocks WorldStatic if it should rest on terrain.
