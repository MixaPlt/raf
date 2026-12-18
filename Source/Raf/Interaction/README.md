# Interaction

Players look at something and press a key to use it: doors, levers, ladders (`Source/Raf/Climbing`), item pickups, and grabbing (`Source/Raf/Grabbing`). A HUD prompt says what the key does, for example "Press 'E' to open door". It works for a listen server and its clients, including on moving vehicles.

## Files

| File | What it is |
|---|---|
| `RafInteractable` | The `IRafInteractable` interface (`CanInteract`, `GetInteractionPrompt`, `InteractLocally`, `Interact`, `BeginFocus` and `EndFocus`, each taking the `URafInteractorComponent`), the `FRafInteractionPrompt` struct with the input it takes (`ERafInteractionInput`: Interact or Grab) and the `RafTraceChannel_Interaction` constant. |
| `RafInteractionLibrary` | Maps trace hits to interactables (the coverage rule below), lists an interactable's covered primitives, and turns the highlight on and off. |
| `RafInteractorComponent` | Lives on the pawn (already on `ARafCharacter`). Finds interactables on the local player's machine and sends interactions to the server. |
| `RafInteractableComponent` | The usual way to make something interactable: a scene component attached to what players aim at. Use it as is with `OnInteracted`, or subclass it. Set Interaction Enabled sends the change to clients at once, as the toggle does. |
| `RafToggleInteractableComponent` | An interactable with a replicated on/off state, for doors, hatches, levers and lights. It sends a change to clients at once, even from actors that update rarely or are dormant, such as outpost modules. |
| `RafToggleMoverComponent` | Moves parts of its actor, such as a door or its leaves, between closed and open places as a toggle's state changes, on every machine. |
| `RafInteractionPromptWidget` | Base class for the HUD prompt widget. |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Local player's machine | Every tick, the interactor traces from the pawn's eyes along the camera direction, through the pawn, what's attached to it and the actor it's set to ignore (`SetIgnoredActor`, such as a held item). It resolves the hit to an interactable, asks for `CanInteract` and `GetInteractionPrompt` (an empty prompt means nothing is focused), calls `BeginFocus`/`EndFocus` when the target changes, and broadcasts `OnFocusChanged` for the HUD. Pressing the prompt's input, Interact or Grab (`Interact(Input)`), calls `InteractLocally` first: an interactable that returns true has handled the press, and nothing goes to the server. The other input does nothing. |
| Server | Otherwise, the press sends `ServerInteract(Interactable)`, a reliable server RPC; a greyed-out prompt sends nothing. The server checks that the interactable is within `InteractionDistance + ServerDistanceTolerance` of the pawn's eyes and that `CanInteract` is true, then calls `Interact`. |
| Every machine | `Interact` changes replicated state, and each machine shows it, for example through `URafToggleInteractableComponent::OnToggled`. |

`SetFocusOverride` keeps an interactor's focus on one interactable whatever the player looks at. A vehicle seat does that for its occupant, so Interact stands up (`Source/Raf/Vehicles/README.md`).

The trace starts at the eyes, not the camera (the user's call), so in this third-person view it aims about 60 cm above the screen center. Don't change it to screen-center aim without asking the user. If they want it changed, override `GetTraceStartAndDirection`.

Blueprint classes can implement `IRafInteractable` too, and casting one of them to it fails. So code that calls an interactable goes through the `Execute_` functions, such as `IRafInteractable::Execute_CanInteract`, and checks for one with `Implements<URafInteractable>()` (`URafInteractionLibrary::IsInteractable`) instead of casting.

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

A hit on `HatchMesh` focuses `Hatch`, and a hit on `Deck` focuses nothing. An interactable attached straight to the hull would cover the whole vehicle. One actor can carry several, like this vehicle's helm and hatch.

An interactable's covered primitives are the ones whose hits resolve to it. They're the meshes that get highlighted, and the server measures reach to them.

### Collision

The `Interaction` trace channel (`ECC_GameTraceChannel1`, `RafTraceChannel_Interaction` in C++, default Block) responds like Visibility: solid geometry blocks it, so players can't interact through walls. Pawn capsules, triggers, overlap volumes, invisible walls, UI, `VehicleHull` and `AirVolume` ignore it. Character meshes and ragdolls block it.

To make part of a large mesh interactable, for example a ramp that's part of a vehicle's body mesh, put a box with the `InteractionVolume` preset over that part and attach the interactable to the box. That preset blocks the Interaction channel and nothing else.

`Config/DefaultEngine.ini` defines the channel, the presets' responses to it and the `InteractionVolume` preset. Give every new collision preset an Interaction response. Without one it blocks the trace, the channel's default, which is wrong for triggers, volumes and other shapes players should aim through.

## Making an interactable

- **No code:** in the Blueprint editor, add a **Raf Interactable** component under the mesh players aim at. Set **Prompt Text** and bind **On Interacted** in the actor's event graph. It runs on the server only, so set replicated (RepNotify) variables there and react to them on every machine. The actor must replicate.
- **On/off things:** use **Raf Toggle Interactable** and bind **On Toggled**, which fires on every machine when the state changes. Read **Is On** at BeginPlay for the starting state: no event comes for it.
- **Moving parts,** such as doors and hatches: add a **Raf Toggle Mover** beside the toggle and list the components it moves in **Parts**, each with its closed and open location and rotation relative to its parent. It follows the actor's toggle, or the one **Toggle Name** names, on every machine. It jumps to the state at BeginPlay, and when the state is set in the frame it begins play, as a load does; otherwise it eases between the two over **Move Time** (0.6 s for doors, the user's call), from wherever the parts are, and ticks only while they move. The test vehicle's door, the airlock's door and the square door use it. Keep it off parts welded into a vehicle's hull (the `VehicleHull` preset): every step re-welds the part and recomputes the hull's mass. Doors aboard are `VehiclePassenger`, which doesn't weld.
- **C++:** subclass `URafInteractableComponent`, override the `_Implementation` functions, and replicate state with `ReplicatedUsing`. Call the owner's `ForceNetUpdate` after changing it, as `SetIsOn` does, so a dormant owner sends it.
- **Things players grab and carry:** a Blueprint of **Raf Physics Prop**, whose **Raf Grabbable** takes Grab (`Source/Raf/Grabbing`).
- **Whole actors,** such as pickups or NPCs: implement `IRafInteractable` on the actor. Override `CanInteract`, because its generated default returns false. `ARafItemDrop` (`Source/Raf/Inventory`) is an example: it covers its whole mesh, greys out its prompt when the player's inventory is full, and adds its item to the interactor's inventories on the server.

Rules:
- **Turn on Replicates** in the actor's Class Defaults (Replication section). Blueprint actors start with it off. Without it, interacting still works on the server, but clients never see the state change. On a server, Raf Toggle Interactable logs a warning about this at play start, and any interactable component logs one the first time `SetInteractionEnabled` changes it. Nothing checks state kept elsewhere, such as a Blueprint's own variables.
- Create interactable components in a C++ constructor or the Blueprint Components panel, so the server can look them up. Components added at runtime only work if they replicate.
- `CanInteract` and `GetInteractionPrompt` run on the local player's machine, so read only replicated state there. A false `CanInteract` greys the prompt out; an empty prompt hides the interactable entirely, as ladders do for a climber.
- **Predicted interactions,** which change the character's movement, handle the press on the player's machine in `InteractLocally` and return true. They send what the server needs through the movement component's moves, so the client doesn't wait a round trip, and the server checks reach there. `URafLadderComponent` (`Source/Raf/Climbing`) is the example.
- **Saving.** An interactable's state is saved with the world when its actor has a Raf Save component (`Source/Raf/Save`; vehicles and item drops have one). `bInteractionEnabled` and the toggle's `bIsOn` are SaveGame fields, and after a load the toggle broadcasts `OnToggled` on the host, as clients' RepNotify does. Mark your own replicated state SaveGame too.
- At play start, an interactable logs a warning if nothing it covers blocks the Interaction channel.

## HUD prompt and input

The prompt is `WBP_InteractionPrompt`, a Widget Blueprint based on `RafInteractionPromptWidget`: a backdrop Border around a TextBlock named `PromptText`, which the C++ fills in. A prompt Blueprint can instead implement **On Prompt Changed**. Set the widget's **Interact Action** and **Grab Action**: it shows the key of the focused prompt's input. The widget finds the owning player and follows whichever pawn it controls, so it works anywhere inside a HUD, and it hides itself while nothing is focused. **Prompt Format** defaults to `Press '{Key}' to {Action}`.

`ARafPlayerController` creates its **HUD Widget Class**, `WBP_HUD` (`Content/UI`), for local players. `WBP_HUD` places the prompt in the top-right cell of a 2×2 grid that splits the screen at its center, so the prompt sits just up and to the right of the screen center. That's the user's call, like the rest of the HUD's layout (see `Source/Raf/UI/README.md`).

`ARafCharacter` binds its **Interact Action** (on Started) to `DoInteract`, which calls `URafInteractorComponent::Interact`, and its **Grab Action** to `DoGrab`, which calls `Interact(Grab)` or lets go of a held item.

## Outline

While an interactable is focused, `URafInteractableComponent` renders its covered meshes into custom depth, with stencil value `HighlightStencilValue`. An actor that implements `IRafInteractable` has to do that itself, in `BeginFocus` and `EndFocus` with `URafInteractionLibrary::SetHighlighted`, as `ARafItemDrop` does. `PP_OutlineCustomDepth` (`Content/Interaction`), a post-process material, draws an edge around what renders into custom depth, and the unbound Post Process Volumes in `Lvl_ThirdPerson` and `Lvl_WorldGenTest` blend it. It doesn't read the custom stencil, so every outline looks the same.
- **Another level:** add `PP_OutlineCustomDepth` to an unbound PostProcessVolume (Infinite Extent) there, or to the camera's post-process settings.
- **A color per interactable type:** set Project Settings > Rendering > Custom Depth-Stencil Pass to "Enabled with Stencil" (`r.CustomDepth=3`), give interactables different stencil values, and make the material read the stencil.

## Testing

`ARafTestVehicle` has a sliding door with a toggle interactable. One-time asset setup:
1. Create `IA_Interact` (Digital) and map it to E in `IMC_Default`.
2. Set it as **Interact Action** on `BP_Character`.
3. Make `WBP_InteractionPrompt` (parent `RafInteractionPromptWidget`, a TextBlock named `PromptText`, **Interact Action** set to `IA_Interact` and **Grab Action** to `IA_Grab`).
4. Place it in the HUD widget that is the **HUD Widget Class** on `BP_PlayerController`. `WBP_HUD` already does both.

In PIE with Net Mode "Play As Listen Server" and 2 players, look at the door from within 2.5 m. The prompt appears, and E slides the door open or shut on every machine. `raf.Interaction.Debug 1` draws the trace, green while it focuses an interactable. The server logs a `LogRaf` line for each interaction it rejects.

## Not done yet

- **Hold-to-interact:** a hold duration on the prompt, with progress on the HUD.
- **Key icons per input device,** for example with CommonUI. The prompt shows the first keyboard key it finds.
