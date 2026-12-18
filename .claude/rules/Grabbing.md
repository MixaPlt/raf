---
paths:
  - "Source/Raf/Grabbing/**"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Interaction/RafInteractable.h"
  - "Source/Raf/Interaction/RafInteractorComponent.*"
  - "Source/Raf/Interaction/RafInteractionPromptWidget.*"
  - "Source/Raf/Outposts/ResearchOutpost.md"
---

# Grabbing

- **The user's calls (2026-12-18):** some interactables are grabbed ("Press 'G' to grab computer"), and an interactable takes one input, Interact or Grab. G grabs, G again or Right Mouse (Secondary Attack) lets go, Left Mouse (Attack) throws. The item is pulled with a capped force to a point along the view from the eyes, turns freely, strongly damped, and keeps its collision. Nobody stands on a held item (after the first test, replacing "players may ride one"): the holder lets go of one it stands on, other characters hop off, and the holder carries its weight. The holder's machine simulates its own copy; the server's is what everyone else sees and what stays after letting go. The first grabbables are the cryo lab's four towers. Saving moved props is the next task, so props get no Raf Save until then; holding aboard vehicles is postponed.
- **`Holder` is the one replicated fact.** The server sets it (`URafGrabbableComponent::SetHolder`), making the holder's pawn the actor's owner and calling `SetAutonomousProxy(true)`. Every machine works the rest out from it, at BeginPlay and on change, the server included: the grabber's held item, Held Angular Damping on the body, and the item's mass on the holder's movement `Mass`.
- **The holder's own copy:** the grabbable turns off its body's `bReplicatePhysicsToAutonomousProxy`, so on the holder's machine, where the actor is an autonomous proxy, the server's physics state never moves it. Only the server and the holder pull (`URafGrabberComponent`, before physics); other machines follow the server's copy through Default physics replication. This bends AGENTS.md's rule that forces run on every machine: a third machine doesn't have the holder's view.
- **Grabbing isn't predicted; letting go and throwing are:** the holder's copy goes at the press, then `ServerRelease` or `ServerThrow` tells the server.
- **Props** are Blueprints of `ARafPhysicsProp` (abstract) that set only the mesh, which needs simple collision, its mass and the prompt. They replicate, so as child actors only the server spawns them; their simulating root comes off its component at play start.
- **Standing on items:** a character rides its movement base, so a held item under its holder would carry the holder as it's pulled. The server lets go of an item that is its holder's base; a held `ARafPhysicsProp` isn't a base for anyone else (`CanBeBaseForCharacter`); `CanInteract` refuses an item a character stands on. Props use CCD, as drops do: a landing character shoves them hard.
- **Weight:** the held item's mass is added to the holder's movement `Mass`, which presses simulating floors (the engine's `ApplyDownwardForce`). Raf uses the character's `Mass` for nothing else.
- **Tunables** are on `BP_Character`'s **Grabber**.
- **Debug:** `raf.Grabbing.Debug` draws the pull on the machines that pull.
