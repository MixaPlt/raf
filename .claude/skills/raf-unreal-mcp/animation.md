# Animation through Unreal MCP

Importing and retargeting clips, probing poses, and editing anim Blueprints. The ladder climb, swim and sitting clips were made this way.

## Importing and retargeting

- **Use editor Python:** write a script in the scratchpad and run it with `py "<path>"` in the Cmd box. Have it write results to a JSON in the scratchpad, not the log.
- **Pipeline:** `FbxImportUI` with `AssetImportTask`, then `IKRigController.apply_auto_generated_retarget_definition` and `apply_auto_fbik`, `IKRetargeterController` (`add_default_ops`, `auto_map_chains`, `auto_align_all_bones(TARGET)`), then the batch retarget. Load the project's `IK_Mannequin` as it is.
- **Batch retarget in 5.8:** `IKRetargetBatchOperation.run_batch_retarget(IKRetargetBatchOperationInputs)` with `assets_to_retarget`, `source_mesh`, `target_mesh`, `ik_retarget_asset`, `search`, `replace`, `target_path` and `overwrite_existing_files`.
- **A Mixamo FBX** imported with `task.save = False` into a temp folder leaves nothing on disk; delete that folder from the editor afterwards.
- **The default Root Motion op** moves the whole pelvis motion, height included, into the root, and with Force Root Lock the body then sits a meter low. Disable it (`set_retarget_op_enabled`) for clips that move vertically.
- **`import_rotation`** (yaw 180) turns a clip rigidly at import.

## Probing poses

- **`AnimPoseExtensions.get_anim_pose_at_time`** (space WORLD is the component's) uses the skeleton's reference proportions unless `AnimPoseEvaluationOptions.optional_skeletal_mesh` is set. With `SKM_Quinn_Simple` it matched PIE to 0.1 cm; without, it was 3-6 cm off.
- **PIE poses:** read bone sockets from editor Python (`UnrealEditorSubsystem.get_game_world()`). `CaptureViewport` with a transform renders the editor world.

## Graphs

- **`write_graph_dsl` appends** to a function graph instead of replacing it. After rewriting, delete the nodes not reachable from the entry.
- **Its type traps:** promotable operators take their type from their consumers (a float `-` feeding a vector multiply turns vector). `Math|Float|Fraction` keeps the sign: use x - Floor(x). An enum-class literal on `Equal(Enum)` fails to connect: use `Utilities|FlowControl|Switch|Switchon<Enum>`.
- **Anim graphs read back empty** through the DSL: use `find_nodes` and `get_node_infos`.
- **Anim graph nodes:** `create_node` takes the type ids `find_node_types` lists on the AnimGraph (`Animation|SkeletalControls|TwoBoneIK`, `Animation|Blends|BlendPosesbybool`, `Animation|Sequences|Play'<clip>'`, `Variables|Default|Get<Var>`). Set a node's bones and spaces with `ObjectTools.set_properties` on the node (`{"Node": {"iKBone": {"boneName": ...}}}`; partial structs work), wire with `connect_pins` by pin index from `get_node_infos`, and set blend times with `set_pin_value`.
- **Don't call `get_connected_subgraph` or read `ShowPinForProperties`:** each returns tens of thousands of characters.
- **Variable defaults:** `ObjectTools.set_properties` on `<package>.Default__<BP>_C`, with `values` as a JSON string. They survive a compile.
