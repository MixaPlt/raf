# Inventory

Players carry items in slot inventories, and containers such as crates and cargo holds are inventories too. The server owns every inventory, and it works for a listen server and its clients. The inventory UI is in `Source/Raf/UI`. Items can be dropped into the world, where they simulate physics, and picked up again. The container interactable comes later (see Not done yet).

## Files

| File | What it is |
|---|---|
| `RafItemDefinition` | `URafItemDefinition`: a data asset per kind of item, with name, description, icon, max stack size and drop mesh. Primary asset type `RafItem`. |
| `RafItemStack` | `FRafItemStack`: an item and a count, which is what a slot holds. |
| `RafInventoryComponent` | A fixed number of slots on any actor. The server changes them, and they replicate: each change goes out at once, even from a dormant owner. `ARafCharacter` has two: `Inventory` (24 slots) and `Hotbar` (8). |
| `RafInventoryUserComponent` | Lives on the pawn (already on `ARafCharacter`). Sends the local player's requests to the server, checks them there, tracks the container the player has open, and drops items into the world. |
| `RafItemDrop` | `ARafItemDrop`: a stack lying in the world. It simulates physics and replicates, and players pick it up with Interact. |
| `RafInventoryDebug.cpp` | The `raf.Inventory.Debug` readout and the `raf.Inventory.*` console commands. Not in shipping builds. |

## How it works

### Slots and stacks

Each inventory has `SlotCount` slots. A slot holds one kind of item, up to that item's `MaxStackSize`; an empty slot is `{null, 0}`. The server creates the slots at BeginPlay and adds `StartingItems`. The hotbar is an inventory of its own, like the main inventory, not a view of its first slots, as in the user's old GnomeSim project. The model is the user's call: fixed slots holding stacks of one item each, with `Inventory` (24 slots) and a separate `Hotbar` (8) on `ARafCharacter`.

### Who runs what

| Where | What happens |
|---|---|
| Server | Owns every inventory. Applies players' requests after checking them. Game code changes inventories directly with `AddItem`, `RemoveItem`, `RemoveFromSlot` and `MoveItem`. |
| Local player's machine | Calls the `Request` functions on its pawn's `InventoryUser`, for example from the UI. It sees the result when the slots replicate; nothing is predicted. |
| Every machine | `OnInventoryChanged` fires whenever an inventory that machine receives changes. The server broadcasts it too, so the host's UI works the same way as a client's. |

### Replication

- Slots replicate as a plain `TArray`: the slot number is the array index, and only changed slots are sent. A fast array wouldn't guarantee the same order on clients, so don't switch to one.
- `bReplicateToOwnerOnly` sends an inventory only to the player who owns its actor. The character's `Inventory` and `Hotbar` set it; containers leave it off so every player nearby receives them. It's applied when the component starts replicating (a `COND_Dynamic` condition), so set it in defaults.
- The open container replicates to its player only.
- Item definitions replicate as asset references. `Config/DefaultGame.ini` registers `/Game/Inventory/Items` as the `RafItem` primary asset type with AlwaysCook, so packaged builds include items that no level refers to.

### Requests

`URafInventoryUserComponent` has four, for the local player's machine:
- `RequestMoveItem(From, FromSlot, To, ToSlot, Count)`. Into an empty slot it moves `Count`, which splits the stack when that's less than all of it. Onto the same item it merges up to the max stack and leaves the rest. Onto a different item it swaps, but only a whole stack.
- `RequestQuickMoveItem(From, FromSlot)`. The whole slot goes to the other side: from the pawn's own inventories into the open container, from the container into the pawn's own inventories, or, with no container open, between the pawn's own inventories.
- `RequestDropItem(From, FromSlot, Count)`. Drops `Count` items into the world (see Drops). The inventory UI sends it when a dragged stack is let go outside the inventory panels.
- `RequestCloseContainer()`. The server just closes the open container.

Each one sends a reliable server RPC. The three that move items (move, quick move and drop) also send the item the client saw in the source slot, and the server checks that:
- each inventory is one of the pawn's own, or the open container while the pawn's eyes are within `MaxContainerDistance` (400 cm) of it;
- the slots exist, and any count is between 1 and the size of the stack;
- the source slot still holds the item the client saw, so two players grabbing the same stack can't both get it.

Rejected requests are logged to `LogRaf`.

### Where added items go

`AddToOwnInventories` adds items the way pickups do. `raf.Inventory.Give` uses it too, and quick moves out of a container add the same way (`GetOwnInventories`, then `AddToInventories`). It first tops up matching stacks in all of the pawn's inventories, then starts new stacks, both in `PickupPriority` order, highest first. `Inventory` has priority 1 and `Hotbar` 0, so new stacks fill the main inventory and the hotbar only takes the overflow. That order is the user's call. `AddItem` fills only the inventory it's called on, so code that gives a player items should use `AddToOwnInventories`.

### Drops

`ARafItemDrop` is a stack lying in the world. It simulates physics (the user's call).

| Where | What happens |
|---|---|
| Server | Spawns drops (`URafInventoryUserComponent::DropItem`, or `ARafItemDrop::SpawnDrop` from game code), simulates their physics, applies pickups and destroys empty drops. |
| Every machine | Receives each drop's item and physics movement (the server's simulation, with clients following it). Shows the item's `DropMesh` at `DropMeshScale`. |
| Local player's machine | Focuses drops with the interaction trace and shows the prompt, for example "Press 'E' to pick up Rope x5". |

- **Dropping.** A drop request passes the same checks as a move (access, slot, count, the item the client saw). The server takes the items out of the slot and tosses them the way the pawn looks: they appear `DropForwardDistance` (60 cm) in front of the eyes, moving at `DropTossSpeed` (250 cm/s) plus the pawn's own velocity. A sphere sweep the size of the item pulls the spot back from a closer wall, so a drop never starts inside one. If the drop fails to spawn, the items go back into the inventory.
- **Picking up.** Drops implement `IRafInteractable`. Interact adds what fits to the player's own inventories (`AddToOwnInventories`, so inventory first, hotbar for overflow) and leaves the rest lying there with a smaller count. The prompt greys out when nothing fits, because the player's own inventories replicate to them. An emptied drop is destroyed.
- **Collision.** The mesh uses the `ItemDrop` preset (`Config/DefaultEngine.ini`): physics against the world and other drops, blocks Visibility and Interaction, and characters and the camera pass through it. CCD keeps small tossed items from tunnelling through floors, and angular damping stops round ones rolling away forever.
- **Late joiners** get drops, their items and their positions through normal actor replication. Picked-up level drops stay gone for them too.
- **Saving.** Drops have a Raf Save component (`Save`), so the world save keeps what they hold and where they lie, and spawns dropped ones again. Placed drops that were picked up stay gone (see `Source/Raf/Save`).
- Drops and pickups are logged to `LogRaf` on the server ("dropped", "picked up", "has no room").
- **Vehicles (deferred on purpose, the user's call).** Nothing aboard a vehicle holds a drop yet: the test vehicle's hull is one solid box, so a drop inside it gets pushed out, and decks are query only. Don't drop items aboard for now.

### Saving

`Slots` is a SaveGame field, and so are `FRafItemStack`'s `Item` and `Count`. The world save (`Source/Raf/Save`) keeps a pawn's `Inventory` and `Hotbar` in its player's record, and other inventories with their actor when the actor has a Raf Save component. A restored inventory replaces its starting items. In `OnRafLoaded` it fits the saved stacks to its current `SlotCount` and the items' max stacks, adds what doesn't fit to that inventory's other slots the way `AddItem` would, logs what's lost (including items whose asset is gone), and broadcasts `OnInventoryChanged`.

### Containers

A container is any inventory that isn't the player's own, opened by that player. The server tracks one open container per player. `OpenContainer(Container, AccessPoint)` (server only) opens one and closes the previous one. The server closes it again when the pawn's eyes get farther than `MaxContainerDistance` from the access point (an interactable, or the container's actor when there is none), or when the container disappears. Containers close on their own like this (the user's call), not only when the player closes the inventory screen. `OnOpenContainerChanged` fires on the server and on the owning player's machine. Nothing in the game opens containers yet; the container interactable is next.

## Making content

- **An item:** create a Data Asset of class `RafItemDefinition` in `Content/Inventory/Items`, named `DA_<Item>`. Set Display Name, Max Stack Size, Icon and Drop Mesh (a mesh with simple collision, since drops will simulate physics).
- **An item icon:** a 32x32 pixel-art PNG with a transparent background, imported into `Content/Inventory/Icons` as `T_Icon_<Item>`. In the texture, set Compression Settings to UserInterface2D, Texture Group to UI, Mip Gen Settings to NoMipmaps, Filter to Nearest (so it stays crisp when the UI scales it up) and Never Stream on.
- **An inventory on an actor:** add a **Raf Inventory** component in a C++ constructor or the Blueprint Components panel, so server RPCs can refer to it. Set Slot Count, Display Name and Starting Items, and turn on Replicates in the actor's Class Defaults: without it clients never see the contents, and the server logs a warning. Add a **Raf Save** component too, so the contents stay with the world.
- Pawns that use inventories need a **Raf Inventory User** component. `ARafCharacter` has one. Its **Drop Class** sets the actor spawned for drops, so a Blueprint subclass of Raf Item Drop can add effects or other physics settings.
- **A drop in a level:** place **Raf Item Drop** (Place Actors panel, or C++ Classes → Raf → Inventory) and set its **Item**. Its mesh and scale come from the item, so the actor's own scale is overwritten.

## For the UI

The inventory screen and grids in `Source/Raf/UI` use this API:

- Find: `ARafCharacter::GetInventory()`, `GetHotbar()` and `GetInventoryUser()`, and `GetOpenContainer()` on the user.
- Read: `GetSlotCount()`, `GetSlot(Index)` and `GetDisplayName()`. A stack's `Item` has `GetDisplayName()`, `Description`, `Icon` and `GetMaxStackSize()`.
- Listen: `OnInventoryChanged` on each inventory, and `OnOpenContainerChanged` on the user (null when the container closes). The server closes containers on its own, so the UI must handle null at any time.
- Act: the `Request` functions. Call `RequestCloseContainer()` when the player closes the inventory screen.
- Keep (inventory, slot index) pairs, never pointers into the slot array. On clients `GetSlotCount()` is 0 until the slots first arrive, and `OnInventoryChanged` fires when they do.

## Testing

The test items are in `Content/Inventory/Items`: `DA_Stone` (stacks to 50), `DA_Rope` (10) and `DA_Lantern` (1). Their icons are in `Content/Inventory/Icons`.

`raf.Inventory.Debug 1` lists the local player's inventories and open container on that player's own screen, and labels every drop with its item and count. Console commands, not in shipping builds:

| Command | What it does |
|---|---|
| `raf.Inventory.Give <item> [count] [player]` | Host only. Adds items the way pickups do. Player 0 is the host, 1 the first client to join. |
| `raf.Inventory.Move <from> <slot> <to> <slot> [count]` | Requests a move. Inventories are named by component (`Inventory`, `Hotbar`) or `container`. The count defaults to the whole stack and isn't checked locally, so bad counts reach the server's checks. |
| `raf.Inventory.QuickMove <from> <slot>` | Requests a quick move. |
| `raf.Inventory.Drop <from> <slot> [count]` | Requests a drop into the world. The count defaults to the whole stack. |
| `raf.Inventory.ListDrops` | Logs every drop this machine has to `LogRaf`: item, count, location, and whether it's still moving. Run it in each window to see what replicated where. |
| `raf.Inventory.PickUpNearest` | Turns the local player toward the nearest drop within reach and presses Interact once the interaction trace focuses it, so a pickup goes through the real interaction path without aiming by hand. It logs the prompt and whether it was greyed out, or what the trace focused if it gave up. |
| `raf.Inventory.Close` | Requests closing the open container. |
| `raf.Inventory.List` | Logs the local player's inventories to `LogRaf`, with "host" or "client" in the header. |
| `raf.Inventory.ListAll` | Logs every inventory this machine has to `LogRaf`, other players' included. On a client, other players' inventories show no slots. |

Each PIE window's console acts for that window's player, and command replies start with `[host]` or `[client]`, so the log shows which window ran what. To drive every player from one console, `raf.Debug.ExecOn <PIE instance> <command>` (`Source/Raf/RafDebug.cpp`, editor only) runs a command as another window's player: instance 0 is the listen server's window, 1 the first client's.

In PIE with Net Mode "Play As Listen Server" and 3 players (the third checks privacy), run `raf.Inventory.Debug 1` in the windows:
1. In the host's window: `raf.Inventory.Give DA_Rope 15 1`. The first client's readout shows Rope x10 and Rope x5 in its `Inventory`.
2. In the first client's window: `raf.Inventory.Move Inventory 0 Hotbar 0 4` splits off 4 rope, `raf.Inventory.Move Inventory 1 Hotbar 0` merges the other 5 onto them, and `raf.Inventory.QuickMove Hotbar 0` sends the hotbar stack back, topping up the first stack to 10 before starting a new one. Only that client's readout changes.
3. In the host's window: `raf.Inventory.Give DA_Lantern 1 1`. In the first client's: `raf.Inventory.Move Inventory 2 Inventory 0` swaps the lantern with the rope.
4. In the first client's window, bad requests that the server rejects with a `LogRaf` line each: `raf.Inventory.Move Inventory 0 Hotbar 0 999` (more than the stack) and `raf.Inventory.Move Inventory 0 Hotbar 50` (no such slot).
5. In the host's window: `raf.Inventory.Give DA_Stone 2000 1`. Stone fills the first client's free `Inventory` slots, then its hotbar, and the log line says how many of the 2000 fit.
6. In the second client's window: `raf.Inventory.ListAll`. The first client's and the host's `Inventory` and `Hotbar` show no slots, because player inventories replicate to their owner only. The same command in the host's window shows everyone's contents.

Drops, in PIE with 2 players in `Lvl_ThirdPerson` (in `Lvl_WorldGenTest` the ground is under water), on the ground rather than aboard the vehicle:
1. In the host's window: `raf.Inventory.Give DA_Rope 15 1` and `raf.Inventory.Give DA_Stone 30 1`.
2. In the client's window, press Tab and drag Rope 10 out of the inventory panel onto the world. A rope coil is tossed out in front of the client's character on both screens, falls and settles, and the slot empties. Right-drag Stone 30 out: 15 stone drop, 15 stay. Letting go of a drag over the panel's background, between slots, changes nothing.
3. The host walks up to the rope and looks at it: "Press 'E' to pick up Rope x10", and the rope is outlined. E moves it into the host's inventory, and the drop disappears on both screens.
4. In the host's window: `raf.Inventory.Give DA_Stone 1590 0`, which leaves room for 10 stone. Picking up the stone drop takes 10, and the drop stays with "pick up Stone x5". The prompt is now greyed out and E does nothing; the server logs "has no room".
5. In the client's window: `raf.Inventory.Drop Inventory 1 3` drops 3 of the next stack through the console, and the log says "dropped".
6. Optional: place a **Raf Item Drop** in the level with its **Item** set. It falls and settles at play start on both screens, and picking it up works the same.

`raf.Inventory.Debug 1` labels every drop, so its count is visible without looking at it.

The same checks run from one console with 3 players, and the results are read from the log (`[host]`/`[client]` lines):
1. `raf.Debug.ExecOn 0 raf.Inventory.Give DA_Rope 15 1` and `raf.Debug.ExecOn 0 raf.Inventory.Give DA_Stone 30 2`.
2. `raf.Debug.ExecOn 1 raf.Inventory.Drop Inventory 0` and `raf.Debug.ExecOn 2 raf.Inventory.Drop Inventory 0 10`, then `raf.Inventory.ListDrops` through `ExecOn` 0, 1 and 2: every machine lists both drops.
3. `raf.Debug.ExecOn 1 raf.Inventory.PickUpNearest`: the server logs the pickup, and the rope is gone from every machine's list.
4. `raf.Debug.ExecOn 0 raf.Inventory.Give DA_Stone 1575 2` leaves the second client room for 5 stone. `raf.Debug.ExecOn 2 raf.Inventory.PickUpNearest` picks up 5 of its 10-stone drop, and a second try logs a greyed-out prompt and sends nothing.
5. `raf.Debug.ExecOn 1 raf.Inventory.Drop Inventory 0 999`: the server refuses it.

## Not done yet

- **Drops aboard vehicles,** deferred on purpose (the user's call): the test vehicle's hull is one solid box and decks are query only, so nothing aboard holds a drop.
- **Merging nearby drops** of the same item, and **despawning** old drops.
- **The container interactable:** an interactable component that opens its actor's inventory, and a test crate.
- **Hotbar selection**, equipping and using items.
- **Per-item state** such as durability. It would be an instanced-struct payload on `FRafItemStack`, and such items wouldn't stack. Its fields would need the SaveGame flag to be saved.
- **Net dormancy** for idle containers, and **weight limits**.
