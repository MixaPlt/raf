# UI

The player's HUD, the inventory screen, the in-game menu, and the inventory grids that show and move items. The UI holds no item state: items, inventories and the open container belong to the Inventory system (`Source/Raf/Inventory`). The UI reads them and sends requests through the possessed pawn's `URafInventoryUserComponent`, and the server decides.

## Files

| File | What it is |
|---|---|
| `RafHUDWidget` | C++ base for `WBP_HUD`. Shows the inventory panels only while the inventory screen is open, and keeps a dragged stack let go over a panel but not on a slot. |
| `RafInventoryScreenComponent` | On `ARafPlayerController`. Whether the local player's inventory screen is open, and which container it shows. |
| `RafGameMenuComponent` | On `ARafPlayerController`. Whether the local player's in-game menu is open, and which page shows next to its buttons. Holds back leaving the settings page until the settings screen lets go. |
| `RafGameMenuWidget` | C++ base for `WBP_GameMenu`: shows the menu and its pages, runs its buttons, and hosts the settings screen (`Source/Raf/Settings`). |
| `RafInventoryGridWidget` | C++ base for `WBP_InventoryGrid`: one slot widget per slot of an inventory, kept up to date. Binds itself to the pawn's Inventory or Hotbar, or the open container. |
| `RafInventorySlotWidget` | C++ base for `WBP_InventorySlot`: one slot's icon, count, highlight and tooltip, plus dragging, dropping and Shift+click. |
| `RafItemDragDropOperation` | The stack being dragged: source inventory, slot and count. Let go over the world, it asks the server to drop the stack there; cancelled with Esc, it keeps it. |

Assets:

| Asset | What it is |
|---|---|
| `Content/UI/WBP_HUD` | The HUD. `BP_ThirdPersonPlayerController` creates it as its **HUD Widget Class** (`ARafPlayerController::HUDWidgetClass`). |
| `Content/UI/WBP_InventoryGrid` | A title over a UniformGridPanel of slots. **Slot Widget Class** is `WBP_InventorySlot`. |
| `Content/UI/WBP_InventorySlot` | A 64×64 slot: dark background, item icon, count at the bottom right, highlight. |
| `Content/Interaction/WBP_InteractionPrompt` | The interaction prompt, placed inside `WBP_HUD`. See `Source/Raf/Interaction/README.md`. |
| `Content/Input/Actions/IA_ToggleInventory` | Opens and closes the inventory screen. Mapped to Tab in `IMC_Default`. |
| `Content/UI/WBP_GameMenu` | The in-game menu. `BP_ThirdPersonPlayerController` creates it as its **Game Menu Widget Class**, above the HUD. |
| `Content/Input/Actions/IA_GameMenu` | Opens the in-game menu and backs out of it. Mapped to Esc in `IMC_Default`, and set as **Game Menu Action** on `BP_ThirdPersonPlayerController`. |

## How it works

### Layout

`WBP_HUD` is a draft that the user lays out further in the designer. Where things go is the user's call: the hotbar at the bottom, the player's inventory on the left, the open container in the remaining space, and the interaction prompt just up and right of the screen center. It's built from boxes and grids rather than canvases, so it adapts to any resolution. As first built:

```
RootOverlay (Overlay)
├─ InventoryLayout (VerticalBox)
│  ├─ InventoryRow (HorizontalBox, fills the height above the hotbar)
│  │  ├─ PlayerInventoryPanel     (top-left of the left third, sized to its grid)
│  │  │  └─ PlayerInventoryGrid    (Source Inventory, 6 columns)
│  │  └─ ContainerInventoryPanel  (top-left of the remaining space, sized to its grid)
│  │     └─ ContainerInventoryGrid (Source Container, 6 columns)
│  └─ HotbarGrid (Source Hotbar, 8 columns, no title, centered at the bottom)
└─ PromptLayer (GridPanel 2×2, split at the screen center)
   ├─ InteractionPrompt (top-right cell, against the center)
   └─ PromptLayerSpacer (keeps the second row and column)
```

The hotbar and the interaction prompt are always there. The inventory panels show only while the inventory screen is open. Each panel's background wraps its grid, as the user asked, and the panel sits at the top-left of its column, so a bigger inventory grows the panel without moving it. A hidden panel keeps its space, so the player panel stays on the left even without a container.

The widget designer ignores runtime visibility, so its preview draws every slot's icon (a white square by default) and highlight. In game, empty slots are dark.

Only the panels and slots take mouse clicks. The root and the layout boxes let clicks through to their children, and the prompt layer ignores the mouse.

### Inventory screen

Everything here runs on the local player's machine, and the screen's state doesn't replicate. The server only knows which container a player has open, and that state lives in the Inventory system.

As in the user's old GnomeSim project (the user's call), the screen opens only when the player presses the Toggle Inventory key (Tab by default) or the server opens a container for them, and it stays open on the player's inventory when the container closes.

- **Tab** calls `ARafCharacter::DoToggleInventory`, which toggles `URafInventoryScreenComponent`. It's bound on Started, so holding the key toggles once.
- **Containers.** The screen follows the possessed pawn's `URafInventoryUserComponent`, switching pawns through the controller's `OnPossessedPawnChanged`. When the server opens a container for the player, the screen opens and shows it next to the player's inventory.
- **When a container closes** on the server's side (out of range, destroyed, or replaced by another), the screen hides the container panel and keeps the player's inventory up.
- **Esc** closes the screen too, before it would open the in-game menu (see below).
- **Closing the screen** with Tab or Esc also asks the server to close the container (`RequestCloseContainer`).
- **While open,** input goes to both the game and the UI and the cursor shows: the player can still move (the user's call), and mouse look works while a mouse button is held. When it closes, input goes back to the game only and the cursor hides, unless the in-game menu is open.

`URafHUDWidget` shows and hides the panels from the screen's `OnInventoryScreenChanged`.

### In-game menu

Everything here runs on the local player's machine, and nothing replicates. Leaving and quitting go through the engine and the Online system.

- **Esc** calls `ARafPlayerController::DoGameMenu`, which backs out one layer at a time (the user's call):
  - During an item drag, Slate takes Esc to cancel the drag, and the stack stays where it was.
  - An open inventory screen closes.
  - Otherwise the menu opens. While it's open, Esc goes from a page back to the buttons, then closes the menu.

  The action is bound on the controller, not the pawn, so it works while the pawn's input is off, and without a pawn.
- **The menu** is a panel on the left with Resume, Settings, Leave Session and Quit Game, over a light blur of the rest of the screen (the user's call). Pages open next to the buttons.
  - **Resume** closes the menu.
  - **Settings** opens the settings page: the settings screen (graphics and controls, `Source/Raf/Settings/README.md`) above a Back button. The page loads the current settings each time it opens. Leaving it any way (Back, Esc, Resume or another button) while it holds unapplied changes asks first, and the menu waits for the answer (`URafGameMenuComponent::CanLeaveSettingsPage`). Esc closes that question first, one layer at a time.
  - **Leave Session** and **Quit Game** always ask first (the user's call). A host with other players connected is also told that everyone else goes back to their main menu.
- **While it's open,** the cursor shows and the possessed pawn takes no input (the user's call): moving, looking, jumping, interacting and the inventory key all stop. The game doesn't pause (the user's call), even for a host playing alone, so the world and the vehicle under the character keep going.
- **Leaving** calls `URafSessionSubsystem::LeaveGame`. A host takes everyone back to the main menu, and each guest's menu says "Host has left the game." A guest leaves alone, and the host plays on.
- **Quitting** closes the game, as the main menu's Quit does. A host's guests go back to their menus with "Lost connection to the host."

`URafGameMenuComponent` holds the state (open, and which page) and `URafGameMenuWidget` shows it.

### Cursor and input

`ARafPlayerController::UpdateUIInput` is the one place that sets the input mode, the cursor and the pawn's input, from both screens: the screens only hold state and broadcast it. While either screen is open, input goes to both the game and the UI and the cursor shows. While the menu is open, the pawn's input is off too (`APawn::DisableInput`), so every character binding stops while the controller's own bindings, Esc among them, keep working. The block moves to a new pawn on respawn. The input mode only changes when the first screen opens or the last one closes, since setting it resets focus and mouse capture. The controller listens to each screen's change event (`OnInventoryScreenChanged`, `OnGameMenuChanged`) and calls `UpdateUIInput`, which reads whether each screen is open. A new in-game screen should work the same way: it holds its state and broadcasts its changes, and the controller listens and reads it in `UpdateUIInput`. The screen itself never calls `SetInputMode`, shows the cursor or turns the pawn's input off. Outside the game, the main menu level's own controller, `ARafMainMenuPlayerController` (`Source/Raf/Online`), sets UI-only input itself and hands game-only input back when the level unloads: `UpdateUIInput` assumes game-only input until a screen first opens.

### Inventory grids

A grid's **Source** says what it shows, and the grid binds itself:

| Source | Shows | Rebinds when |
|---|---|---|
| Inventory | The possessed pawn's main inventory (`ARafCharacter::GetInventory`) | The player possesses another pawn |
| Hotbar | The possessed pawn's hotbar (`ARafCharacter::GetHotbar`) | The player possesses another pawn |
| Container | The container the inventory screen shows | The screen opens, closes or changes container |
| Manual | Whatever `SetInventory` is given | Never on its own |

It makes one slot widget per slot and rebuilds them whenever the inventory's `OnInventoryChanged` fires: on the server when it changes the slots, on clients when the change arrives. On clients an inventory has no slots until its first replication, so a grid can be empty for a moment. A UniformGridPanel `SlotPanel` lays slots out in rows of **Columns**; any other panel just adds them in order.

Each slot shows the item's icon, its count for items that stack, and a tooltip with the item's name and description. While the inventory screen is open (the controls and the look of a drag are the user's call):
- **Left drag** carries the whole stack and **right drag** carries half, rounded up. The carried stack's icon and count follow the cursor without a slot background (a copy of the slot Blueprint with `SlotBackground` hidden). The slot the drag started from stays highlighted until the drag ends.
- **Dropping on a slot** asks the server to move the items there (`RequestMoveItem`): into an empty slot, onto the same item (merging up to the max stack), or onto a different item (a swap, whole stacks only, so the UI doesn't send a half-stack swap the server would refuse).
- **Shift+click** sends the whole stack to the other side (`RequestQuickMoveItem`): between the player's inventories and the open container, or between the inventory and the hotbar when no container is open.
- **Letting go outside the inventory panels** drops the carried items into the world (`URafInventoryUserComponent::RequestDropItem`): the whole stack, or half after a right drag. Slots take drops over them, and `URafHUDWidget` keeps a stack let go over a panel's background, so only drops over the world reach the drag operation's `DragCancelled`, which sends the request. A drag that ends because the screen closed drops nothing, and neither does one cancelled with Esc or by the window losing focus: Slate's own cancels come with no mouse button. The gaps between hotbar slots have no panel behind them, so letting go there drops too.

Nothing is predicted. The slots change when the server's result replicates, which on a listen server's host is immediate.

## Making content

The slot and grid Blueprints, as first built:

```
WBP_InventorySlot (parent RafInventorySlotWidget)
SlotSize (SizeBox, 64×64)
└─ SlotOverlay (Overlay)
   ├─ SlotBackground  (Border, dark; hidden in the drag visual)
   ├─ ItemIcon        (Image)
   ├─ CountText       (TextBlock, bottom right)
   └─ HighlightBorder (Border, light; on hover and on a drag's source slot)

WBP_InventoryGrid (parent RafInventoryGridWidget)
GridLayout (VerticalBox)
├─ TitleText (TextBlock, the inventory's name)
└─ SlotPanel (UniformGridPanel)
```

C++ finds `ItemIcon`, `CountText`, `HighlightBorder`, `SlotBackground`, `SlotPanel` and `TitleText` by name, so keep those names and widget types. Everything else can be restyled or rearranged.

The in-game menu, as first built:

```
WBP_GameMenu (parent RafGameMenuWidget)
MenuRoot (Overlay, Visible: takes every click while the menu shows)
├─ ScreenBlur (BackgroundBlur, fills the screen, Blur Strength 3)
└─ MenuLayout (HorizontalBox)
   ├─ MenuPanel (Border, dark, full height, as wide as its buttons)
   │  └─ MenuButtons (VerticalBox, centered vertically)
   │     ├─ ResumeButton   ("Resume")
   │     ├─ SettingsButton ("Settings")
   │     ├─ LeaveButton    ("Leave Session")
   │     └─ QuitButton     ("Quit Game")
   └─ PageArea (Overlay, fills the rest; pages Collapsed until shown)
      ├─ SettingsPage (Border, fills the area with 40 px padding): SettingsTitle, SettingsScreen (WBP_Settings, fills), SettingsBackButton ("Back")
      └─ ConfirmPage (Border, centered): ConfirmText, ConfirmButtons (ConfirmButton, CancelButton)
```

C++ finds the seven buttons, `SettingsPage`, `ConfirmPage` and `ConfirmText` by name, and the optional `SettingsScreen`. The settings page fills its area so the settings lists have room to scroll. The buttons have **Is Focusable** off, so a click doesn't leave keyboard focus on them, where Space (jump) would press them again. **Blur Strength** on `ScreenBlur` sets how light the blur is. The questions are **Leave Confirm Text**, **Quit Confirm Text** and **Host Warning Text** in the class defaults; `ConfirmText`'s own text is a designer placeholder.

- Keep the widget names `PlayerInventoryPanel` and `ContainerInventoryPanel` in `WBP_HUD`: `URafHUDWidget` finds them by name. Anything inside them shows and hides with them.
- **A slot Blueprint** (parent `RafInventorySlotWidget`) needs an Image named `ItemIcon` and a TextBlock named `CountText`. A widget named `HighlightBorder` is optional and shows on hover and on the slot a drag started from. A widget named `SlotBackground` is optional too: the drag visual hides it, so only the icon and count follow the cursor. The slot code sets their visibility, and the slot itself takes the mouse. Implement **On Stack Shown** for extra visuals.
- **A grid Blueprint** (parent `RafInventoryGridWidget`) needs a panel named `SlotPanel` and may have a TextBlock named `TitleText`. Set **Slot Widget Class**.
- **A grid in a HUD:** add `WBP_InventoryGrid` anywhere and set **Source**, **Columns** and **Show Title** on that instance. **Preview Slot Count** fills the designer with empty slots to lay it out.
- The interaction prompt works anywhere in a HUD; it finds the possessed pawn's interactor itself.

## Testing

In PIE with Net Mode "Play As Listen Server" and 2 players. The `raf.Inventory.*` commands are described in `Source/Raf/Inventory/README.md`.
1. In the host's window: `raf.Inventory.Give DA_Rope 15 1` and `raf.Inventory.Give DA_Lantern 1 1`. Only the client's grids change: its hotbar stays empty, and its inventory shows Rope 10, Rope 5 and the lantern (no count, since lanterns don't stack). Hovering a slot shows the item's tooltip.
2. In the client's window, press Tab. The inventory panel shows a 6×4 grid titled Inventory, and the cursor appears. The host's window doesn't change.
3. Drag Rope 5 onto an empty hotbar slot: while dragging, only its icon and count follow the cursor, and its slot stays highlighted until the drop. It moves. Right-drag Rope 10 onto another empty slot: 5 move. Drag one rope stack onto the other: they merge up to 10. Drag the lantern onto a rope stack: they swap.
4. Shift+click a hotbar stack: it goes back to the inventory, topping up matching stacks first.
5. Drag a stack out of the panel onto the world: it's tossed out in front of the character on both screens, and the slot empties once the server agrees. Letting go over the panel's background, between slots, changes nothing. `Source/Raf/Inventory/README.md` covers picking drops up.
6. Repeat in the host's window after `raf.Inventory.Give DA_Stone 60 0`. Then try moving items aboard the moving greybox vehicle (not dropping them: drops aboard vehicles aren't handled yet).
7. Opening a container needs the Inventory system's container interactable. When one opens, its grid shows next to the player's, and items drag both ways.

The in-game menu, in each window. In the editor, Esc is PIE's Stop shortcut and never reaches the game, so first rebind Stop to Shift+Esc in Editor Preferences > General > Keyboard Shortcuts > Play World (a per-user setting):
1. Esc opens the menu on the left, over a light blur, with the cursor. Movement keys, the mouse, Space, E and Tab do nothing, and the character stops; the other window sees it standing. Esc or Resume closes the menu, and the controls come back.
2. Tab, then Esc: the inventory screen closes, and the next Esc opens the menu. Start dragging a stack and press Esc: the drag ends and the stack stays in its slot, with nothing dropped.
3. Settings shows the settings screen; `Source/Raf/Settings/README.md` tests it. With nothing changed, Back returns to the buttons, and so does Esc; Esc again closes the menu.
4. As the client: Leave Session asks first, and Cancel keeps playing. Confirm takes the client's window to the main menu, while the host plays on and logs the guest leaving.
5. As the host, with the client connected: the question adds that everyone else goes back too. Confirm takes both windows to the main menu, and the client's says "Host has left the game."
6. Quit Game asks, and Confirm ends the game (in PIE, the whole session).
7. Aboard the moving `BP_GreyboxVehicle`, open the menu: the character keeps riding the vehicle, and is still aboard after Resume.

`raf.UI.Debug 1` prints each state change of the local player's inventory screen and in-game menu on screen.

## Not done yet

- **Hotbar selection** and using items.
- **Audio settings** on the settings page (see `Source/Raf/Settings/README.md`).
- **Keyboard and gamepad navigation** of the inventory screen and the in-game menu, gamepad Start for the menu, and key or button icons per device. The menu's buttons don't take keyboard focus yet.
- **An Invite button** in the menu (`IOnlineExternalUI::ShowInviteUI`). Shift+Tab invites for now.
- **Open and close animations,** and a touch button for the menu (it would call `ARafPlayerController::DoGameMenu`).
- **Predicting moves.** A client's slots change only once the server's result replicates, a network round trip after the drop.
- **A tooltip widget.** Slots use the engine's plain text tooltip.
