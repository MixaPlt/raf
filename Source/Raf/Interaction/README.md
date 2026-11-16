# Interaction

Players look at something and press a key to use it: doors, levers and item pickups now, grabbing later. A HUD prompt says what the key does, for example "Press 'E' to open door". It works for a listen server and its clients, including on moving vehicles.

## Files

| File | What it is |
|---|---|
| `RafInteractable` | The `IRafInteractable` interface, the `FRafInteractionPrompt` struct and the `RafTraceChannel_Interaction` constant. |
| `RafInteractionLibrary` | Maps trace hits to interactables (the coverage rule below), lists an interactable's covered primitives, and turns the highlight on and off. |
| `RafInteractorComponent` | Lives on the pawn (already on `ARafCharacter`). Finds interactables on the local player's machine and sends interactions to the server. |
| `RafInteractableComponent` | The usual way to make something interactable: a scene component attached to what players aim at. Use it as is with `OnInteracted`, or subclass it. |
| `RafToggleInteractableComponent` | An interactable with a replicated on/off state, for doors, hatches, levers and lights. |
| `RafInteractionPromptWidget` | Base class for the HUD prompt widget. |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Local player's machine | Every tick, the interactor traces from the pawn's eyes along the camera direction. It resolves the hit to an interactable, asks for `CanInteract` and `GetInteractionPrompt`, calls `BeginFocus`/`EndFocus` when the target changes, and broadcasts `OnFocusChanged` for the HUD. |
| Server | Pressing Interact sends `ServerInteract(Interactable)`. The server checks that the interactable is within `InteractionDistance + ServerDistanceTolerance` of the pawn's eyes and that `CanInteract` is true, then calls `Interact`. |
| Every machine | `Interact` changes replicated state, and each machine shows it, for example through `URafToggleInteractableComponent::OnToggled`. |

The trace starts at the eyes, not the camera, so in this third-person view it aims about 60 cm above the screen center. That's a deliberate choice; override `GetTraceStartAndDirection` to change it.

### Which interactable a hit belongs to

`URafInteractionLibrary::FindInteractable` checks, in order:
1. The hit primitive, if it implements `IRafInteractable` itself.
2. Walking up from the hit primitive without leaving its actor, the first interactable attached directly to the current level. So an interactable covers the component it's attached to and everything under that component, and the one attached closest to the hit wins.
3. An interactable that is the actor's root component. It covers the whole actor.
4. The actor, if it implements `IRafInteractable`.

```
BP_CargoVehicle
└─ Hull
   ├─ Deck               no prompt
   ├─ HelmMesh
   │  └─ Helm            Raf Interactable "take the helm"
   └─ HatchMesh
      └─ Hatch           Raf Toggle Interactable "open hatch"
```

A hit on `HatchMesh` focuses `Hatch`, and a hit on `Deck` focuses nothing. An interactable attached straight to the hull would cover the whole vehicle.

An interactable's covered primitives are the ones whose hits resolve to it. They're the meshes that get highlighted, and the server measures reach to them.

### Collision

The `Interaction` trace channel (`ECC_GameTraceChannel1`, default Block) responds like Visibility: solid geometry blocks it, so players can't interact through walls. Pawn capsules, triggers, overlap volumes, invisible walls, UI, `VehicleHull` and `VehicleBoarding` ignore it. Character meshes block it.

To make part of a large mesh interactable, for example a ramp that's part of a vehicle's body mesh, put a box with the `InteractionVolume` preset over that part and attach the interactable to the box. That preset blocks the Interaction channel and nothing else.

## Making an interactable

- **No code:** in the Blueprint editor, add a **Raf Interactable** component under the mesh players aim at. Set **Prompt Text** and bind **On Interacted** in the actor's event graph. It runs on the server only, so set replicated (RepNotify) variables there and react to them on every machine. The actor must replicate.
- **On/off things:** use **Raf Toggle Interactable** and bind **On Toggled**, which fires on every machine.
- **C++:** subclass `URafInteractableComponent`, override the `_Implementation` functions, and replicate state with `ReplicatedUsing`.
- **Whole actors,** such as pickups or NPCs: implement `IRafInteractable` on the actor. Override `CanInteract`, because its generated default returns false. `ARafItemDrop` (`Source/Raf/Inventory`) is an example: it covers its whole mesh, greys out its prompt when the player's inventory is full, and adds its item to the interactor's inventories on the server.

Rules:
- **Turn on Replicates** in the actor's Class Defaults (Replication section). Blueprint actors start with it off. Without it, interacting still works on the server, but clients never see the state change. On a server, Raf Toggle Interactable logs a warning about this at play start, and any interactable logs one the first time its state changes.
- Create interactable components in a C++ constructor or the Blueprint Components panel, so the server can look them up. Components added at runtime only work if they replicate.
- `CanInteract` and `GetInteractionPrompt` run on the local player's machine, so read only replicated state there.
- **Saving.** An interactable's state is saved with the world when its actor has a Raf Save component (`Source/Raf/Save`; vehicles and item drops have one). `bInteractionEnabled` and the toggle's `bIsOn` are SaveGame fields, and after a load the toggle broadcasts `OnToggled` on the host, as clients' RepNotify does. Mark your own replicated state SaveGame too.
- At play start, an interactable logs a warning if nothing it covers blocks the Interaction channel.

## HUD prompt and input

The prompt is `WBP_InteractionPrompt`, a Widget Blueprint based on `RafInteractionPromptWidget`: a backdrop Border around a TextBlock named `PromptText`, which the C++ fills in. A prompt Blueprint can instead implement **On Prompt Changed**. Set the widget's **Interact Action** to the action whose key it should show. The widget finds the owning player and follows whichever pawn it controls, so it works anywhere inside a HUD, and it hides itself while nothing is focused. **Prompt Format** defaults to `Press '{Key}' to {Action}`.

`ARafPlayerController` creates its **HUD Widget Class**, `WBP_HUD` (`Content/UI`), for local players. `WBP_HUD` places the prompt in the top-right cell of a 2×2 grid that splits the screen at its center, so the prompt sits just up and to the right of the screen center.

`ARafCharacter` binds its **Interact Action** (on Started) to `DoInteract`, which calls `URafInteractorComponent::Interact`.

## Outline

While an interactable is focused, `URafInteractableComponent` renders its covered meshes into custom depth, with stencil value `HighlightStencilValue`. Nothing draws an outline from that yet. To add one:
1. Make a post-process material that draws an edge around pixels that have custom depth.
2. Add it to an unbound PostProcessVolume (Infinite Extent) in the level, or to the camera's post-process settings.
3. For a color per interactable type, set Project Settings > Rendering > Custom Depth-Stencil Pass to "Enabled with Stencil" (`r.CustomDepth=3`) and give interactables different stencil values.

## Testing

`ARafGreyboxVehicle` has a sliding door with a toggle interactable. One-time asset setup:
1. Create `IA_Interact` (Digital) and map it to E in `IMC_Default`.
2. Set it as **Interact Action** on `BP_ThirdPersonCharacter`.
3. Make `WBP_InteractionPrompt` (parent `RafInteractionPromptWidget`, a TextBlock named `PromptText`, **Interact Action** set to `IA_Interact`).
4. Place it in the HUD widget that is the **HUD Widget Class** on `BP_ThirdPersonPlayerController`. `WBP_HUD` already does both.

In PIE with Net Mode "Play As Listen Server" and 2 players, look at the door from within 2.5 m. The prompt appears, and E opens or closes the door on every machine. `raf.Interaction.Debug 1` draws the trace, green while it focuses an interactable. The server logs a `LogRaf` line for each interaction it rejects.

## Not done yet

- **Hold-to-interact:** a hold duration on the prompt, with progress on the HUD.
- **The outline material.**
- **Grabbing:** planned as a grabbable interactable plus a grabber component on the character. The interactor will need an "active interaction" so the next press releases. The trace already ignores actors attached to the pawn.
- **Key icons per input device,** for example with CommonUI. The prompt shows the first keyboard key it finds.
