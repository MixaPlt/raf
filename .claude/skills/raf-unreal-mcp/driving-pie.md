# Driving PIE players

More recipes for a two-player PIE test (listen server and one client, one process). `SKILL.md` has the basics: the Cmd box, `raf.Debug.ExecOn`, `Input.+action` and reading state.

## Typing during PIE

- **Typed keys can reach the game.** PIE gives the client window focus. If the Cmd textbox isn't focused, `Type` sends the first keys to a game window (W/A/S/D walk, E interacts) and the command arrives mangled. Before typing: `Windows` select index 0, `Click` the textbox, and `Snapshot` its menu until it shows `[focused]`; then check each `Cmd:` line in the log.
- **While the PIE viewport holds the mouse,** clicking the textbox doesn't focus it: `PressKey Shift+F1` first.
- **Keys can leak even when focused.** While player state matters, type only short commands without W/A/S/D/E or spaces, or use Python files.
- **Python files instead of typing.** Before PIE, type one `py "<scratchpad>/watch.py"` that registers an editor tick callback running Python files dropped into a scratchpad folder; every later step goes through files. Unregister it afterwards. Run each step as its own file so frames pass between them.
- **From Python:** `unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()`, `GameplayStatics.get_player_controller(w, 0)`, then `pawn.set_actor_location(...)` and `pc.set_control_rotation(...)`. The `Do*` functions are BlueprintCallable, but `pawn.do_interact()` on a client has done nothing where `raf.Debug.ExecOn 1 Input.+action IA_Interact` worked. The server interactor's `InteractWith(<interactable>)` runs the real server checks without aiming.

## Moving and aiming

- **Walking distance depends on frame rate:** two back-to-back `Type` calls moved 13 cm, and a 0.35 s sleep between them about 170 cm at 57 fps. A closed door stops a character, so overshooting toward a wall is safe.
- **Placing and aiming** without noclip: `raf.Debug.ExecOn 0 BugItGo X Y Z Pitch Yaw 0`, then `raf.Debug.ExecOn 0 Walk` (BugItGo leaves ghost mode on). `WaitFor` on a prompt ("open door") confirms the aim. ControlRotation can't be set through ObjectTools.
- **In `raf.Debug.Noclip`** the controller possesses nothing, so `BugItGo` only turns the view; `Input.+key S` moves the spectator at the noclip speed. Ending noclip puts the character at the spectator's eyes, so end it over ground or follow with `raf.World.GoToMegastructure`.
- **Positions:** `ActorTools.get_actor_transform` on `/Game/World/UEDPIE_0_Lvl_WorldGenTest.Lvl_WorldGenTest:PersistentLevel.BP_ThirdPersonCharacter_C_0` (the host), or ObjectTools on a character's `CollisionCylinder` `RelativeLocation`.
- **A clear start:** with some seeds the greybox vehicle in `Lvl_WorldGenTest` spawns pushed by rock and the second player can fail to spawn. `raf.World.Seed 664949861` is clear; set it back to 0 afterwards.

## Reading state

- **The interactor's `Focus`** is Transient and can't be read; read the replicated state it changes instead.
- **Water:** `raf.Debug.ExecOn <n> raf.Water.List` logs each window's volumes and every character's air or water state.
- **Stopping an engine:** `raf.VehicleParts.Damage RightEngine.Thruster 1000`.
- **A Blueprint default edited on the CDO** reaches spawned pawns only after `BlueprintTools.compile_blueprint`.

## Input and settings

- **A rebound key:** `Input.+key <Key>` goes through the player's mappings, so it tests a rebinding; `Input.+action` skips the keys.
- **The settings screen:** `Click` the key, `PressKey V`, `Click` Apply, and check for `Settings: bound ...` in `LogRaf`. Reset to Defaults and Apply afterwards: bindings save to the project's `Saved/SaveGames`. If Apply ignores clicks after hours of PIE, restart the editor.

## Close-up captures

The spring arm is hard to aim. Take the pawn's `CameraComponent`, `set_absolute(True, True, True)`, `set_world_location_and_rotation` to a spot worked out from a component's transform, and `set_field_of_view`. `mesh.get_socket_location('<bone>')` gives bone positions to compare with targets. Python can't spawn actors into the PIE world.
