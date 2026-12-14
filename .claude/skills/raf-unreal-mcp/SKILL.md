---
name: raf-unreal-mcp
description: Recipes for driving Raf's Unreal editor through the unreal-mcp server - finding tools, editing Blueprints, widgets, instanced sub-objects and collision, importing and reimporting meshes, saving assets and levels, Live Coding, and running and driving two-player PIE. Use before calling unreal-mcp tools in this project; AGENTS.md's Unreal MCP rules still apply.
---

# Unreal MCP in Raf

The project enables Epic's experimental `ModelContextProtocol`, `AllToolsets` and `LiveCodingToolset` plugins. The server starts with the editor.

## Tools

- **Which editor:** call tools only on the editor you launched (AGENTS.md). One editor holds the server's port, 8000: before the first call, and after any editor restart, check that the port's owner is your editor (on the Mac, `lsof -nP -iTCP:8000 -sTCP:LISTEN` against `pgrep -fl UnrealEditor`). The port can stay busy for a few seconds after an editor quits, and an editor launched then serves no MCP (`HttpListener unable to bind` in its log). Headless `-game` runs and commandlets never take the port.
- **Discover, then call.** With Tool Search on (`bEnableToolSearch`, the default), only `list_toolsets`, `describe_toolset` and `call_tool` are listed. Read a toolset's schema with `describe_toolset`, by the full name `list_toolsets` gives (`UMGToolSet.UMGToolSet`). Raf uses `BlueprintTools` (`read_graph_dsl` reads a graph as text), `ObjectTools` (`get_properties`/`set_properties` on class defaults and placed actors), `SceneTools`, `ActorTools`, `AssetTools`, `EditorAppToolset` (PIE, screenshots) and `LogsToolset` most.
- **Selecting assets:** `EditorAppToolset.SelectAssets` times out while no Content Browser is open. `SlateInspectorToolset.PressKey` with `Ctrl+SpaceBar` opens the Content Drawer.
- **Screenshots:** `EditorAppToolset.CaptureEditorImage` returns base64; decode it to a PNG in the scratchpad and read that. With the editor in the background, captures can repeat an old frame (compare with the last one), and they never show the debug canvas (`stat fps`, on-screen messages). `CaptureViewport` renders the editor world, not PIE.

## Editing

- **Widgets:** the user adjusts widgets by hand, so read a tree before editing it. `UMGToolSet` (`GetWidgets`, `AddWidget`, `WrapWidgets`, `RenameWidget`, `CompileWidgetBlueprint`) takes full object paths (`/Game/UI/WBP_HUD.WBP_HUD`). Get property names from `ObjectTools.list_properties` first: UMG's are camelCase, Raf's C++ ones PascalCase.
- **Instanced sub-objects** (input modifiers, Player Mappable Key Settings): `set_properties` creates one from a class path, as in `{"playerMappableKeySettings": {"refPath": "/Script/EnhancedInput.PlayerMappableKeySettings"}}`. Read the property back for the new object's path, then set its fields. Send an array whole, with unchanged elements as they read. Inline objects inside assets are templates, so the tools can set only their `EditAnywhere` properties, not `EditInstanceOnly` ones.
- **Blueprint components:** `ActorTools.add_component` with a Blueprint component as the owner attaches under it; reach inherited C++ components through the CDO (`BlueprintTools.get_default_object`). Setting `BodyInstance.CollisionProfileName` stores the preset's name without applying it in the open editor, so also set `CollisionEnabled`, `ObjectType` and `CollisionResponses.ResponseArray`, emptying the array first: it won't change size in one call.
- **Placed copies keep old values:** `set_properties` on a Blueprint's component template (`BP_X_C:Comp_GEN_VARIABLE`) doesn't reach actors already in the open level, compiling doesn't either, and setting the instance's component is undone when the actor reconstructs. Don't save that level. Reload it without saving: `unreal.EditorLoadingAndSavingUtils.load_map` (it doesn't prompt) to another map and back, then read the instance's values before PIE. A class default set on `Default__BP_X_C` behaves the same. Check `git status` for an unexpected `.umap` change before calling an asset edit done.
- **Property traps:** `CapsuleRadius` is clamped to the current half height, so set `CapsuleHalfHeight` first, in its own call. An `FTransform` inside a struct reads and writes as `{"location": {x,y,z}, "rotation": {pitch,yaw,roll}, "scale": {x,y,z}}`; other keys are ignored without an error. Reading a Blueprint with the graph tools marks it unsaved.
- **Importing meshes:** `StaticMeshTools.import_file` only creates assets: for an existing name it logs "already exists" and changes nothing. There's no reimport tool, and AGENTS.md rules out deleting the asset to import it again. To reimport in place, keeping references, material assignments and Collision Complexity, run an import task in the console (see "Console commands"; `py` works because the toolsets load the Python plugin):
  `py import unreal; t = unreal.AssetImportTask(); t.filename = '<absolute path>.fbx'; t.destination_path = '/Game/<System>/<Model>'; t.destination_name = 'SM_<Name>'; t.replace_existing = True; t.automated = True; t.save = False; unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); print('REIMPORT', t.imported_object_paths)`
  Read the `LogPython` line, check the triangle count, material slots and `BodySetup`, then save. A task without `options` recomputes normals: for a mesh from Blender, give it the pipeline `raf-blender`'s Importing describes. `InterchangeManager.reimport_asset` does nothing for these assets and returns None.
- **Saving:** `AssetTools.save_assets` takes object paths (`/Game/Vehicles/BP_TestVehicle.BP_TestVehicle`) and saves only dirty packages. To force a re-save without changing content, `ActorTools.add_tag` then `remove_tag` (on a Blueprint, on its CDO). `Lvl_ThirdPerson`'s actors live in `__ExternalActors__` packages: save all (`save_assets` with an empty list), or one actor by its full object path, then check `git status`. `Lvl_WorldGenTest` keeps its actors in the map file: save it by package path (`/Game/World/Lvl_WorldGenTest`), since its object path fails and `SceneTools.save_actor` refuses actors that aren't external. Before re-saving packages, build the editor if the checkout moved since its last build: a stale build drops the saved values of properties it doesn't know. While PIE runs, `save_assets` fails with a misleading "Asset does not exist", and the user can start PIE mid-turn, so check `IsPIERunning` before each batch of edits.
- **Finding a name in binary packages:** `strings -a <file> | grep <name>`, or `LC_ALL=C /usr/bin/grep -rl --include='*.uasset' --include='*.umap' <name> Content`. `git show` gives an LFS pointer; `git cat-file --filters HEAD:<path>` gives the file.

## Live Coding

`LiveCodingToolset.CompileLiveCoding` compiles into the running editor and returns the compiler output. Use it only where Live Coding exists (your `DevMachines/` file) and AGENTS.md's Which build allows it.

## PIE

- `StartPIE` uses the editor's Play settings and takes `{"options": {"bSimulate": false, "playMode": "PlayMode_InViewPort", "warmupSeconds": 5}}`; `GetLogEntries` reads `LogRaf` afterwards.
- **Two players:** `PlayNumberOfClients` on `/Script/UnrealEd.Default__LevelEditorPlaySettings` (through `ObjectTools`) sets how many windows PIE opens. It's the user's setting: read it first and set it back afterwards.
- **A throwaway world:** to leave the user's `PIE_<map>` save alone, set `PIEWorld` on `/Script/Raf.Default__RafSaveEditorSettings` to another name before PIE, and back afterwards.
- **Console commands:** with `SlateInspectorToolset`, `Observe` the `menu` that holds the "Cmd" combobox so its textbox gets a ref, `Click` the textbox, clear it (`PressKey` `Ctrl+A`, then `BackSpace`: leftover text joins your command), then `Type` with `submit`. An import with warnings opens a Message Log window that takes the keys: close it (`Windows`) first. In single-process PIE, `raf.Debug.ExecOn <instance> <command>` runs a command as another window's player (0 is the listen server's).
- **Driving players:** `raf.Debug.ExecOn <n> Input.+action IA_Move X=0 Y=1` walks forward until `Input.-action IA_Move`; `Input.+action IA_Interact`, then `-action`, presses Interact once. In `raf.Debug.Noclip`, move the view with `Input.+key S` and `Input.-key S`. A client leaves with `raf.Debug.ExecOn 1 disconnect` and comes back with `raf.Debug.ExecOn 1 open 127.0.0.1:17777`.
- **Checking state:** SlateInspector snapshots show UMG text such as prompts. Read replicated properties (a door's `bIsOn`) in both the `UEDPIE_0_…` and `UEDPIE_1_…` worlds; actor names can differ between them.
- **In the background,** with Use Less CPU when in Background on, PIE runs at a few frames per second and the terrain takes about 40 s to fill. Wait for `the terrain around the players is ready` from `[host]` and `[client]` in the log, not for a fixed time.
- **More:** `driving-pie.md` in this folder has typing safely during PIE, placing and aiming a player, rebinding tests and close-up captures.

## Animation

`animation.md` in this folder: importing and retargeting clips, probing poses, anim graph nodes and `write_graph_dsl`'s traps.
