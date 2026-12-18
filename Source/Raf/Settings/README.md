# Settings

The settings screen and what it edits: graphics on one tab, controls on the other. It shows in the in-game menu (Esc > Settings) and in the main menu (Settings), and both hosts use the same `WBP_Settings`. Nothing here replicates: graphics belong to the PC, and controls belong to each local player.

## Files

| File | What it is |
|---|---|
| `RafGameUserSettings` | Raf's `UGameUserSettings`: the engine's graphics settings plus field of view, anti-aliasing method and brightness. One per PC. |
| `RafInputUserSettings` | Raf's `UEnhancedInputUserSettings`: Enhanced Input's key bindings plus mouse and gamepad look sensitivity and invert Y. One per local player. |
| `RafLookSettingsModifier` | Input modifier ("Raf Look Settings") that applies a player's look sensitivity and invert Y to a look action. |
| `RafSettingsWidget` | C++ base for `WBP_Settings`: the tabs, the rows, Apply, Revert and Reset to Defaults, and the two questions (keep display settings, apply before leaving). |
| `RafSettingRowWidget` | C++ base for `WBP_SettingRow` and `WBP_SettingHeader`: a label and one control (options, slider or checkbox), or just a section title. |
| `RafKeyBindingRowWidget` | C++ base for `WBP_KeyBindingRow`: an action's name and its two key selectors. |
| `../RafCameraZoomComponent` | On `ARafCharacter`: the mouse wheel (`IA_Zoom`) moves the camera boom between **Min Distance** and **Max Distance** (0 to 800 cm), **Step Distance** (50 cm) a notch, gliding over **Smoothing Time**. At 0 cm the view is first person (see Camera zoom). Local only; nothing replicates or saves. |
| `../RafPlayerCameraManager` | Applies the field of view setting to whatever camera the local player views through. `ARafPlayerController` uses it by default. |

Assets:

| Asset | What it is |
|---|---|
| `Content/Settings/WBP_Settings` | The settings screen. **Setting Row Class**, **Header Row Class** and **Key Binding Row Class** point at the three row Blueprints. |
| `Content/Settings/WBP_SettingRow` | One setting: label on the left, a 320 px value column on the right. |
| `Content/Settings/WBP_SettingHeader` | A section title. |
| `Content/Settings/WBP_KeyBindingRow` | One action and its two key selectors. |
| `Content/UI/WBP_GameMenu` | Holds a `WBP_Settings` named `SettingsScreen` on its settings page. |
| `Content/Online/WBP_MainMenu` | Settings button, and a `SettingsPanel` holding a `WBP_Settings` named `SettingsScreen` and a Back button. |

## How it works

### Where settings live, and what the engine provides

| Settings | Engine system | Saved to |
|---|---|---|
| Graphics: window mode, resolution, VSync, frame rate limit, quality, render scale, plus Raf's field of view, anti-aliasing method and brightness | `UGameUserSettings`, subclassed as `URafGameUserSettings`. `[/Script/Engine.Engine] GameUserSettingsClassName` in `Config/DefaultEngine.ini` makes the engine create Raf's class. | `GameUserSettings.ini`, one per PC: `%LOCALAPPDATA%\Raf\Saved\Config\Windows\` in packaged builds, `Saved/Config/WindowsEditor/` in the editor. Scalability goes in its `[ScalabilityGroups]` section. |
| Controls: key bindings, look sensitivity, invert Y | Enhanced Input User Settings (on by default in 5.8), subclassed as `URafInputUserSettings`. `UserSettingsClass` in `Config/DefaultInput.ini` names it. | A SaveGame slot, `Saved/SaveGames/EnhancedInputUserSettings.sav`, one per local player. Only customized keys are stored. |

The engine has no settings screen. Lyra's GameSettings plugin is a sample that needs CommonUI and CommonGame, so Raf has its own small screen instead. Key capture uses UMG's Input Key Selector.

Steam Cloud can sync both files later with Steam Auto-Cloud (configured on Steamworks, no code). Graphics usually stay per PC.

### The screen

- **Two tabs:** Graphics and Controls. The rows are built in C++ (`BuildRows`, and `RebuildKeyRows` for key bindings) from the row Blueprints, so a new setting is a C++ change and every row looks the same.
- **Changes wait for Apply (the user's call).** Revert drops them. Reset to Defaults loads the defaults of the tab that shows, still waiting for Apply. Apply and Revert are disabled while nothing changed.
- **Leaving with unapplied changes asks first (the user's call):** Apply, Discard or Cancel. That covers every way off the page: Back, Esc, Resume and the other menu buttons in game, and Back and Esc in the main menu. Esc and Back on the open question close it and stay on the page. Another menu button keeps the question up, and the answer then goes where that button leads.
- **Display changes ask to be kept (the user's call).** After Apply changes the window mode or resolution, "Keep these display settings?" counts down `DisplayConfirmSeconds` (15). Keep confirms them, and Revert, Esc, leaving the page or the countdown running out puts the previous ones back (`UGameUserSettings::RevertVideoMode`). The question is answered before the leave question finishes.
- **Hosts:** the menus call `BeginEditing` whenever they show the screen, so it always starts from what's applied, and `RequestLeave` before hiding it. In game, `URafGameMenuComponent::CanLeaveSettingsPage` holds any menu change that leaves the settings page until the screen lets go (`ContinueNavigation`). The main menu does the same in `URafMainMenuWidget`. A new place that shows the screen must call `BeginEditing` and `RequestLeave` too.

### Graphics

| Row | Options | What it sets |
|---|---|---|
| Window Mode | Fullscreen, Borderless, Windowed | `SetFullscreenMode`. Borderless always uses the desktop resolution. |
| Resolution | Supported fullscreen modes, or window sizes that fit the desktop | `SetScreenResolution`. Greyed out while borderless. |
| VSync | On/off | `SetVSyncEnabled` |
| Frame Rate Limit | Unlimited, 30 to 240 (**Frame Rate Limits**) | `SetFrameRateLimit` |
| Brightness | 0 to 100, 50 is the engine's gamma 2.2 | `UEngine::DisplayGamma`, from **Min/Max Brightness Gamma** (1.7 to 2.7) |
| Field of View | 70 to 110 degrees (**Min/Max Field Of View**) | Read by `ARafPlayerCameraManager` every frame |
| Quality Preset | Low to Cinematic, or Custom when the groups differ | Every quality group at once. Render scale stays. |
| Render Scale | Auto, 50% to 100% (**Render Scales**) | Scalability's resolution quality (`r.ScreenPercentage`). Auto is the project's default screen percentage. |
| Anti-Aliasing | Off, FXAA, SMAA, TAA, TSR (**Anti Aliasing Methods**) | `r.AntiAliasingMethod`. Until a player picks one, the project's from Project Settings > Rendering. Saved as `AntiAliasingOverride`, an int that's -1 until then (see below). |
| View Distance … Shading | Low to Cinematic, one row per group | The scalability groups. Landscape isn't shown; the preset sets it. |

**Auto-Detect** (graphics tab) runs the engine's hardware benchmark, a short hitch, and loads the quality and render scale it recommends, waiting for Apply.

**In the editor,** applying a window mode or resolution during PIE would resize the editor's own window (PIE's viewport sits in it, and `FSceneViewport::ResizeFrame` runs for play worlds). So `URafGameUserSettings::ApplyAndSave` only saves those two in the editor, and the screen says so. VSync saves but doesn't apply in the editor either, and no note says so. The engine's `BaseEngine.ini` sets `r.VSync` for the editor (`[SystemSettingsEditor]`), so `UGameUserSettings` leaves it alone there, and the editor's windows, PIE's included, sync to `r.VSyncEditor` anyway. Everything else applies in PIE. Scalability, frame rate, anti-aliasing and gamma are global settings, so the editor viewport keeps them after PIE ends; field of view only changes players' views. Test display modes and VSync in Standalone or a packaged build.

The project's own anti-aliasing is None (`r.AntiAliasingMethod=0`), so out of the box the AA quality group does nothing and render scales below 100% aren't upscaled. Players who pick TSR get both.

The choice is saved as an `int32`, not as an `EAntiAliasingMethod` property: an enum property can't hold "not set". It used to store `AAM_MAX` for that, which saves as `AntiAliasingMethod=(INVALID)`. Loading that logged an error at every start, and the cook treats any logged error as a failure, so packaging failed. A leftover `AntiAliasingMethod` line in an old `GameUserSettings.ini` is now ignored. Keep "not set" values out of saved enum properties.

### Field of view

`ARafPlayerCameraManager::UpdateViewTarget` scales the view's FOV by the setting over **Reference Field Of View** (90, the follow camera's FOV). A camera at 90° shows the player's setting exactly, and any later camera keeps its ratio, so a zoomed camera stays zoomed. It applies to the local player's view only; a server's camera managers for remote players are left alone.

### Camera zoom

The notch that reaches 0 cm switches `URafCameraZoomComponent` to first person, and the next notch out puts back what it changed:
- **The camera** sits at the pawn's eyes: the boom's pivot moves to **Base Eye Height** (70 cm in `BP_Character`, 158 cm above the floor, about 90% of the 175 cm body as in most games: the user's call, 2026-12-16) above the capsule's center, and the camera's own offset (30 cm to the right in `BP_Character`) goes. The interaction trace starts there too, so Interact aims at the screen center. It's standing eye height in a seat too, since only the animation sits (the user's call, 2026-12-15).
- **The body** is hidden from its own player (Owner No See) and keeps its shadow (Cast Hidden Shadow). It still turns toward movement (the user's call, 2026-12-15).

### Controls

| Row | What it sets |
|---|---|
| Mouse > Sensitivity, Invert Y | `URafInputUserSettings` mouse values, used by the Raf Look Settings modifier on `IA_MouseLook` (**Device** Mouse) |
| Gamepad > Look Sensitivity, Invert Y | The gamepad values, used by the modifier on `IA_Look` (**Device** Gamepad) |
| Key bindings | Enhanced Input player-mapped keys, two slots per action |

Sensitivity is a multiplier on the project's own look speed, so 1.0 changes nothing; the sliders run from **Min/Max Look Sensitivity** (0.1 to 3). The modifier reads the local player's settings on every input, so applied changes take effect at once.

**Key bindings.** Enhanced Input lists a mapping as rebindable when it has Player Mappable Key Settings with a name. Mappings with the same name form one row; each key in that row is a slot, in the order the mapping context lists them.

| Row (name) | First slot | Second slot | Where the name is set |
|---|---|---|---|
| Move Forward (`MoveForward`) | W | Up | Per mapping in `IMC_Default` (Override Settings) |
| Move Backward (`MoveBackward`) | S | Down | Same |
| Move Left (`MoveLeft`) | A | Left | Same |
| Move Right (`MoveRight`) | D | Right | Same |
| Jump (`Jump`) | Space Bar | empty | On `IA_Jump` |
| Crouch (`Crouch`) | C | empty | On `IA_Crouch` |
| Interact (`Interact`) | E | empty | On `IA_Interact` |
| Inventory (`Inventory`) | Tab | empty | On `IA_ToggleInventory` |
| Attack (`Attack`) | Left Mouse Button | empty | On `IA_Attack` |
| Grab (`Grab`) | G | empty | On `IA_Grab` |
| Secondary Attack (`SecondaryAttack`) | Right Mouse Button | empty | On `IA_SecondaryAttack` |

- The movement keys need a name per direction: with one name for all of `IA_Move`, every movement key would land in one row and each would get every other key's swizzle and negate modifiers.
- **Camera zoom** is the mouse wheel on `IA_Zoom` (Axis1D, wheel up moves closer), in `IMC_Default` without Player Mappable Key Settings, so it isn't on the Controls tab.
- **Esc stays fixed** (it's the menu and back key, and cancels a key capture), and so do **gamepad buttons**: the gamepad Jump and Crouch mappings are set to Ignore Settings, and gamepad has no Interact, Inventory or Menu buttons yet. The key selectors refuse gamepad keys and key combinations.
- **A key does one thing (the user's call).** Binding a key that another slot uses unbinds it there. When that slot belongs to another action, a note says which action lost it ("E was unbound from Interact."). An unbound slot shows "Unbound". Right-clicking a key clears it.
- `IMC_Default` is registered with every local player's user settings by `DefaultMappingContexts` in `Config/DefaultInput.ini` (Register With User Settings on, Add Immediately off). Only that registration lists its keys, in game and in the main menu alike: `ARafPlayerController` adds the context in game without registering it, and the main menu's `ARafMainMenuPlayerController` adds no contexts.
- Apply calls `MapPlayerKey` for each changed slot (an unbound slot is `EKeys::Invalid`), then `ApplySettings` and `AsyncSaveSettings`. Enhanced Input rebuilds the live mappings itself on the next frame.

## Making content

- **A new rebindable action:** give the Input Action Player Mappable Key Settings with a unique **Name**, a **Display Name** and a **Display Category** (the section the row goes under), or set them per mapping in the mapping context with Setting Behavior "Override Settings" when one action has several keys that mean different things. Mark gamepad mappings of a rebindable action "Ignore Settings". Add the name to **Key Binding Order** to place the row; names not listed follow in name order. Its list is the C++ default in `RafSettingsWidget.h`, which `WBP_Settings` doesn't override. A new mapping context needs its own `DefaultMappingContexts` entry with Register With User Settings ticked and Add Immediately unticked, like `IMC_Default`'s (a new entry starts with both the other way round). The engine then never applies it, so one that's on in game also goes in Default Mapping Contexts on `BP_PlayerController`, as `IMC_Default` does, for `ARafPlayerController` to add.
- **A new look action:** add the Raf Look Settings modifier to it and set **Device**.
- **Row Blueprints:** `WBP_SettingRow` needs a TextBlock `Label` and may have a ComboBoxString `ValueCombo`, a Slider `ValueSlider`, a TextBlock `ValueText` and a CheckBox `ValueCheck`; C++ shows only the control a row uses. `WBP_SettingHeader` has only `Label`. `WBP_KeyBindingRow` needs `Label` and an Input Key Selector `PrimaryKey`, and may have `SecondaryKey`. Implement **On Row Set Up** to style rows by kind.
- **The screen:** `WBP_Settings` as first built:

```
WBP_Settings (parent RafSettingsWidget)
SettingsRoot (Overlay)
├─ SettingsLayout (VerticalBox, fills)
│  ├─ TabRow: GraphicsTabButton ("Graphics"), ControlsTabButton ("Controls")
│  ├─ TabSwitcher (WidgetSwitcher, fills): GraphicsScroll > GraphicsList, ControlsScroll > ControlsList
│  ├─ NoticeText (notes such as "E was unbound from Interact.")
│  └─ ButtonRow: AutoDetectButton, ResetButton, ButtonSpacer, RevertButton, ApplyButton
├─ LeavePrompt (Border, dims the screen; Collapsed until needed)
│  └─ LeavePromptPanel > LeavePromptText, LeaveApplyButton, LeaveDiscardButton, LeaveCancelButton
└─ DisplayPrompt (Border, the same)
   └─ DisplayPromptPanel > DisplayPromptText, DisplayKeepButton, DisplayRevertButton
```

  C++ finds the buttons, `TabSwitcher`, `GraphicsList`, `ControlsList`, `LeavePrompt`, `DisplayPrompt` and `DisplayPromptText` by name; `AutoDetectButton` and `NoticeText` are optional. The tab that shows has its button disabled; implement **On Tab Changed** for better tab styling. The buttons have **Is Focusable** off, as in the in-game menu. The question texts are in the class defaults (**Display Confirm Format**, **Key Unbound Format**, **Editor Display Note**, **Auto Detect Note**); `LeavePromptText` is designer text. The designer previews a few sample rows.
- **A new setting:** add an id to `RafSettingsWidgetPrivate::ESettingId`, a row in `BuildRows`, its display in `RefreshRow`, its edit in `HandleRowValueChanged`, and a field in `FRafGraphicsSettings` or `FRafLookSettings` with its read, write and default.

## Testing

In PIE with Net Mode "Play As Listen Server" and 2 players. Every apply, revert and rebind goes to `LogRaf` with a `Settings:` prefix; `raf.Settings.Debug 1` also prints them on screen. Rebinding Stop to Shift+Esc (see `Source/Raf/UI/README.md`) lets Esc reach the game.

1. **Client window, Esc > Settings.** The Graphics tab lists Display and Quality rows with the current values; Apply and Revert are disabled. The Controls tab lists Mouse, Gamepad, then Movement (Move Forward W/Up, Move Backward S/Down, Move Left A/Left, Move Right D/Right, Jump Space Bar/Unbound, Crouch C/Unbound) and Actions (Interact E, Inventory Tab, Attack Left Mouse Button, Grab G, Secondary Attack Right Mouse Button).
2. **Look.** Set Mouse Sensitivity to 2.00 and tick Invert Y, then Apply. Resume: mouse look is twice as fast and up/down is flipped. The host's look is unchanged (in one PIE process both players share the save slot, but the host's settings object only reloads on its next start). Reset to Defaults on the Controls tab, then Apply, brings 1.00 back.
3. **Rebinding.** Click Interact's first key, press F: it shows F, and Apply enables. Click Jump's second key and press F: Interact's first slot shows Unbound, and the note says "F was unbound from Interact." Apply, Resume: F and Space jump, and E does nothing. Click a key and press Esc: the capture cancels and the menu stays open. Reset to Defaults and Apply to restore.
4. **Unapplied changes.** Change VSync, then press Esc: the question asks to apply. Cancel stays; Esc closes the question and stays. Esc again and Discard: the page goes back to the buttons, and VSync is as before. Change it again and click Resume: the question shows again, and Apply closes the menu with VSync applied.
5. **Graphics in PIE.** Pick Quality Preset Low and Apply: the scene drops to low quality in both windows (scalability is global in one process). Field of View 110 and Apply: the client's view widens; the host's too, since it's one PC. Brightness 80: brighter. Anti-Aliasing TSR: edges smooth out. Window Mode Windowed and Apply: the note says it's saved for Standalone and packaged games, and nothing resizes. Set things back afterwards: the editor viewport keeps them.
6. **Main menu.** Play `Lvl_MainMenu`, click Settings: the panel covers the menu with the same screen. Change a key and press Esc: the question shows. Discard, and Back returns to Host, Settings and Quit.
7. **Standalone or packaged.** Window Mode Fullscreen and Apply: the countdown shows. Do nothing: after 15 s the window comes back. Apply again and Keep: it stays, and restarting the game keeps it. `Saved/Config/Windows/GameUserSettings.ini` has a `[/Script/Raf.RafGameUserSettings]` section, and `Saved/SaveGames/EnhancedInputUserSettings.sav` exists after a controls Apply.
8. **Aboard the moving `BP_TestVehicle`:** open Settings, change the field of view and Apply. The character keeps riding, and the view widens.
9. **Camera zoom.** In the client window, scroll up: the camera glides closer, a notch at a time. The last notch switches to first person: the view moves to the eyes, the body disappears but its shadow stays, and Interact's prompt picks what's at the screen center. Walk around: the view doesn't swing as the body turns. The host still sees the client's character, and the host's camera doesn't move. Scroll down: the first notch brings the body back with the camera beside the head, and it backs off to 800 cm. Repeat aboard the moving vehicle and in a seat, where first person stays at standing eye height.

## Not done yet

- **Audio settings** (master, music, effects volumes): Raf has no sound classes or mixes yet.
- **Gamepad rebinding** and per-device key icons. Gamepad also needs Interact, Inventory and Menu buttons first.
- **Keyboard and gamepad navigation** of the screen.
- **Running Auto-Detect on first launch.** A fresh install starts at the engine's default quality (Epic).
- **HDR output,** motion blur (off project-wide) and dynamic resolution.
- **Key binding conflicts with UI keys:** Shift+click quick-move and mouse drags in the inventory are Slate input, not Enhanced Input, so binding Shift or a mouse button elsewhere doesn't warn.
