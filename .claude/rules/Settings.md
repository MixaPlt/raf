---
paths:
  - "Source/Raf/Settings/**"
  - "Source/Raf/RafPlayerCameraManager.*"
  - "Source/Raf/RafCameraZoomComponent.*"
  - "Source/Raf/RafPlayerController.*"
  - "Source/Raf/RafCharacter.*"
  - "Source/Raf/UI/RafGameMenuWidget.*"
  - "Source/Raf/UI/RafGameMenuComponent.*"
  - "Source/Raf/Online/RafMainMenuWidget.*"
  - "Config/DefaultEngine.ini"
  - "Config/DefaultInput.ini"
---

# Settings

- **The user's calls:** changes wait for Apply; Revert drops them; Reset to Defaults resets the shown tab. Leaving with unapplied changes asks Apply, Discard or Cancel. A new window mode or resolution reverts after 15 s unless kept. A key does one thing: binding a used key unbinds it elsewhere, with a note when another action loses it.
- **Engine classes:** graphics are `URafGameUserSettings` (`GameUserSettingsClassName` in `Config/DefaultEngine.ini`), one per PC; controls are `URafInputUserSettings` (`UserSettingsClass` in `Config/DefaultInput.ini`), one per local player. Nothing replicates.
- **Hosts** of `WBP_Settings` (both menus) call `BeginEditing` when they show it and `RequestLeave` before hiding it.
- **Taken keys:** Esc opens the menu, and Shift+Tab Steam's overlay.
- **Rebindable keys:** mappings with named Player Mappable Key Settings, on the action (`IA_Jump`, `IA_Crouch`, `IA_Interact`, `IA_ToggleInventory`, `IA_Grab`, `IA_Attack`, `IA_SecondaryAttack`) or per mapping in `IMC_Default` (the move directions). Players' bindings are saved under those names. A rebindable action's gamepad mappings must be Ignore Settings.
- **Mapping contexts:** a context's keys show on the Controls tab only if its `DefaultMappingContexts` entry in `Config/DefaultInput.ini` has Register With User Settings on (`ARafPlayerController` adds contexts without registering them). Keep Add Immediately off, like `IMC_Default`'s, and put an always-on context in Default Mapping Contexts on `BP_PlayerController`.
- **Look sensitivity and invert Y** are the Raf Look Settings modifier on `IA_MouseLook` (Device Mouse) and `IA_Look` (Device Gamepad); a new look action needs it, with its Device set.
- **Field of view:** `ARafPlayerCameraManager`, used as it is (not abstract), applies it as a ratio to the camera's own FOV, so gameplay FOV changes still work.
- **Camera zoom (the user's call, 2026-12-04):** the mouse wheel moves the camera 50 cm a notch between 0 and 800 cm, smoothed; `URafCameraZoomComponent` on `ARafCharacter`, `IA_Zoom`, not rebindable. At 0 cm it's first person (2026-12-15): the camera at the pawn's eyes (`BaseEyeHeight`, standing height in seats too) and the body still turning toward movement (the user's calls), hidden from its player with its shadow kept.
- **In the editor,** window mode, resolution and VSync save but don't apply; they apply in Standalone and packaged games.
