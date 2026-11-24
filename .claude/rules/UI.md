---
paths:
  - "Source/Raf/UI/**"
  - "Source/Raf/RafPlayerController.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/Interaction/RafInteractionPromptWidget.*"
  - "Source/Raf/Inventory/RafInventoryUserComponent.*"
  - "Source/Raf/Inventory/RafInventoryComponent.*"
  - "Source/Raf/Settings/RafSettingsWidget.*"
  - "Source/Raf/Online/RafMainMenuPlayerController.*"
---

# UI

- **The user's calls:**
  - `WBP_HUD` is the user's hand-refined draft, built from boxes and grids, not canvases: the inventory on the left, the open container beside it, the hotbar at the bottom, the interaction prompt up and right of the center.
  - Left drag carries a stack, right drag half, Shift+click quick-moves, and letting go outside the panels drops it. A drag shows only the icon and count, and the source slot stays highlighted.
  - The inventory screen, as in the user's GnomeSim, opens only with Toggle Inventory (Tab by default) or when the server opens a container, stays open on the player's inventory when the container closes, and lets players move.
  - Esc backs out one layer at a time: a drag, the inventory screen, a menu page, then the menu. The menu, `WBP_GameMenu`, is a panel on the left over a light blur: Resume, Settings, Leave Session and Quit Game, the last two asking first. The pawn takes no input while it's open, and the game never pauses.
- **HUD:** `ARafPlayerController::HUDWidgetClass` holds `WBP_HUD`, whose base, `URafHUDWidget`, finds `PlayerInventoryPanel` and `ContainerInventoryPanel` by name.
- **Grids:** `URafInventoryGridWidget` (`WBP_InventoryGrid`) shows its Source: the pawn's Inventory or Hotbar (only on an `ARafCharacter`) or the open container.
- **Screens:** an in-game screen keeps its state in an unreplicated component on the player controller and broadcasts it, as `URafInventoryScreenComponent` and `URafGameMenuComponent` do, and gets a place in `ARafPlayerController::DoGameMenu`'s Esc order. Only `ARafPlayerController::UpdateUIInput` sets the input mode, cursor and pawn input, from those states. `ARafMainMenuPlayerController` sets its own and hands game-only input back when its level unloads, which `UpdateUIInput` relies on. A screen showing the open container handles `OnOpenContainerChanged(null)` at any time.
- **No gameplay state in the UI:** screens read replicated state and send requests to the server, as the grids do through `URafInventoryUserComponent`; nothing is predicted.
