# Grabbing

Players grab loose objects, hold them in front of them, let go of them and throw them. A held item stays physics, pulled toward a point in front of the eyes. It works for a listen server and its clients.

## The user's calls

All from 2026-12-18:
- **Grabbing is an interaction** with its own input: the HUD says "Press 'G' to grab computer". An interactable takes one input, Interact or Grab, since two would overload the interface.
- **Holding:** the item is pulled with a capped force to a point on the line from the eyes along the view. It turns freely, strongly damped, and keeps its collision.
- **Controls:** G grabs; G again or Right Mouse lets go; Left Mouse throws.
- **Nobody stands on a held item:** the holder lets go of one it ends up standing on, and other characters hop off a held one. The holder still carries the item's weight.
- **The holder's machine simulates its own copy** of the held item. The server's copy is what everyone else sees and what stays after letting go.
- **The first grabbables** are the cryo lab's four computer towers; its monitors, keyboards and chairs stay fixed.

## Files

| File | What it is |
|---|---|
| `RafGrabbableComponent` | `URafGrabbableComponent`, an interactable that takes Grab. It goes under a primitive that simulates physics, which it makes grabbable. Holds the replicated `Holder`, and makes the server hand the holder's machine its own copy. |
| `RafGrabberComponent` | `URafGrabberComponent`, on the character as `Grabber`: the tunables, the hold point, the pull, letting go and throwing (`ServerLetGo`). |
| `RafPhysicsProp` | `ARafPhysicsProp`, the abstract base of prop Blueprints: a simulating static mesh as the root, replicated with its movement, and a grabbable under it. |

Elsewhere:

| File | What it does for grabbing |
|---|---|
| `Interaction/RafInteractable` | A prompt's `Input`, Interact or Grab. |
| `Interaction/RafInteractorComponent` | `Interact(Input)` acts only on a prompt for that input. `SetIgnoredActor` lets the trace pass through the held item. |
| `Interaction/RafInteractionPromptWidget` | **Grab Action** gives the key a Grab prompt shows. |
| `RafCharacter` | `Grabber`, **Grab Action**, **Attack Action** and **Secondary Attack Action**, bound to `DoGrab`, `DoAttack` and `DoSecondaryAttack`. |
| `Content/Outposts/ResearchOutpost/BP_ResearchOutpost_Computer` | The computer tower prop: `SM_ResearchOutpost_Computer`, 12 kg, "grab computer". |
| `Content/Input/Actions/IA_Grab`, `IA_Attack`, `IA_SecondaryAttack` | G, Left Mouse and Right Mouse in `IMC_Default`, rebindable (Settings). |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Holder's machine | G on a prompt that takes Grab sends the usual `ServerInteract`. Once `Holder` arrives, it pulls its own copy of the item every tick, from its own view, and its interaction trace passes through the item. G again or Right Mouse lets go at once, and Left Mouse throws at once along the view; then it sends `ServerLetGo`, with the view's direction for a throw. |
| Server | Checks reach and `CanInteract`: nobody holds the item and the pawn holds nothing. Sets `Holder`, makes the holder's pawn the item's owner and `SetAutonomousProxy(true)`. Pulls its own copy from the holder's view, which arrives with each of the holder's moves. Lets go on `ServerLetGo` (throwing its copy if asked), when the item's center gets farther than **Break Distance** from the hold point, when the holder's pawn stands on the item, when nobody controls the pawn, and when the pawn or the item goes. Letting go clears the owner and `SetAutonomousProxy(false)`. |
| Every machine | Works the hold out from `Holder`: the holder's grabber holds the item, the item's angular damping is **Held Angular Damping**, and its mass is added to the holder's movement `Mass`, which presses simulating floors (the engine's `ApplyDownwardForce`). Late joiners get `Holder` with the item. |
| Other machines | Don't pull: they show the server's copy, which replicates like an item drop's (Default physics replication). |

While someone holds an item, it shows nobody a prompt. A pawn holds one item at a time: other grabbables' prompts grey out while it holds one.

### The pull

The hold point is **Hold Distance** from the pawn's eyes (`GetPawnViewLocation`) along its view (`GetViewRotation`, the control rotation): the interaction trace's line. Before physics, the grabber turns the gap into a force on the item's center of mass: a critically damped velocity servo that heads for the hold point while moving with it, with **Hold Response Time** its time constant. The item's weight is added in, and the total is capped at **Hold Force**: 300 N lifts about 30 kg, and heavier items drag. The pull never turns the item; collisions do, damped by **Held Angular Damping**.

### The holder's own copy

On the holder's machine the item's actor is an autonomous proxy, and the grabbable turns off its body's `bReplicatePhysicsToAutonomousProxy`, so the server's physics state never moves that copy: it follows the holder's own view without a round trip of lag. Every other connection gets a simulated proxy (the engine downgrades the role for connections that don't own the actor). The server's copy trails the holder's by about half a round trip.

Grabbing isn't predicted; letting go and throwing are (see the table). Once the server's `Holder` reaches the holder, the item is a simulated proxy again, and its copy slides onto the server's: after a throw, it's pulled back by about the throw's speed times half a round trip.

### Standing on items

A character rides what it stands on (its movement base), so a held item under its own holder would carry the holder as it's pulled. Nobody stands on a held item:
- **The holder** may land on it, and the server lets go once the item is the pawn's movement base.
- **Other characters** hop off: a held `ARafPhysicsProp` isn't a base for them (`CanBeBaseForCharacter`), as another pawn's head isn't.
- **Nobody grabs** an item a character stands on (`CanInteract`).

A character that lands on a prop shoves it with the engine's push force, so props use CCD, as item drops do, to stay above thin floors.

### Props in outposts

A module holds props as Child Actor components. Props replicate, so only the server spawns them, and clients get the server's. Their simulating root comes off the child actor component at play start, where it stood.

## Making content

- **A prop:** a Blueprint based on **Raf Physics Prop**. Set the **Mesh**'s static mesh, which needs simple collision, its **Mass (kg)** (Physics > Mass in Kg, overridden), and the **Grabbable**'s **Prompt Text**, such as "grab computer". Everything else comes from C++: the `PhysicsActor` collision preset, simulating physics, CCD, replicated movement.
- **In a module or anywhere else:** add it as a Child Actor component, or place it in a level.
- **Tuning:** the numbers are on `BP_Character`'s **Grabber**.

## Testing

`raf.Grabbing.Debug 1` draws each pull, green under Hold Force and yellow at it. The server logs each grab and each letting go to `LogRaf`, with why when it lets go on its own.

In PIE with Net Mode "Play As Listen Server" and 2 players, in a fresh world (`Source/Raf/Save`), in the test outpost's cryo lab (`Source/Raf/Outposts/Greybox.md`):
1. **Prompt:** look at a tower under a desk: "Press 'G' to grab computer" and an outline. E does nothing.
2. **Grab:** G pulls it toward a point in front of the eyes in both windows. Under its desk it presses up against the desk top; step back and look down to slide it out, then look up to lift it. Turn and walk: it follows; collisions turn it, and it settles. The other player sees it held and gets no prompt on it, and E still opens a door behind it for the holder.
3. **Let go:** G again drops it, and so does Right Mouse; both windows show it land in the same place.
4. **Throw:** Left Mouse throws it along the view; it lands in the same place in both windows. With the inventory screen open (Tab), the mouse buttons do nothing to the held item.
5. **Wedged:** hold it behind a wall or under a desk and walk away: past 3 m it's let go, and the server logs why.
6. **Standing on it:** hold an item, look down and jump onto it: it's let go, stays above the floor, and standing on it is steady; the server logs "the pawn stands on it". The other player jumping onto a held item hops off it. Stand on a tower: its prompt is greyed for both players.
7. **Lag:** repeat 2 to 4 with `NetEmulation.PktLag 100`: the holder's own item follows at once; the other window's trails a little and agrees once it's let go.
8. **Rebinding:** in Esc > Settings > Controls, bind Grab to another key: the prompt shows the new key.

Holding aboard a vehicle isn't handled (see Not done yet), so there's no vehicle pass.

## Not done yet

- **Saving moved props:** the next task. Props stand where their module puts them after a reload, until a Raf Save can keep them without spawning them twice.
- **Holding aboard vehicles,** postponed with no date: props use the `PhysicsActor` preset and Default replication, so a vehicle's hull blocks them like a wall, and decks have no physics collision (the Vehicles README's Gaps).
- **Drop and throw hints** while holding.
- **Grabbable item drops.**
