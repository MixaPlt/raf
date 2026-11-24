---
paths:
  - "Source/Raf/Inventory/**"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/UI/RafInventory*"
  - "Source/Raf/UI/RafItemDragDropOperation.*"
  - "Source/Raf/UI/RafHUDWidget.*"
  - "Config/DefaultEngine.ini"
  - "Config/DefaultGame.ini"
---

# Inventory

- **The user's calls:** fixed slots of one item each; `ARafCharacter` has `Inventory` (24) and a separate `Hotbar` (8), as in the user's GnomeSim. Pickups top up matching stacks, then fill `Inventory`, then the hotbar. Containers close on their own once the player's eyes are farther than `MaxContainerDistance` (400 cm). Drops simulate physics; drops aboard vehicles are deferred.
- **Giving items:** use `URafInventoryUserComponent::AddToOwnInventories`, which fills in the pickup order (`PickupPriority`); `AddItem` fills only the inventory it's called on.
- **Items** are `URafItemDefinition` assets in `Content/Inventory/Items`, whatever they're for: it's the only folder the `RafItem` asset type scans, and the debug commands look there. A drop mesh needs simple collision.
- **Authority:** only the server changes inventories; players call `URafInventoryUserComponent`'s `Request` functions. Moves, quick moves and drops send the item the client saw, and the server checks it, the slots, the count and access (own inventories, or the open container within `MaxContainerDistance`).
- **Replication:** slots are a plain replicated `TArray`, so the index is the slot; don't switch to a fast array, whose order clients don't keep. `bReplicateToOwnerOnly` (`COND_Dynamic`) keeps player inventories private, and the open container replicates to its player only.
- **Containers:** nothing opens one yet; a container interactable is next.
- **Drops:** `ARafItemDrop` is used as it is (not abstract) and takes its mesh from the item's `DropMesh`. Its `ItemDrop` preset blocks Interaction and lets characters and the camera through.
