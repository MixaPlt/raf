---
name: raf-blender
description: Raf's rules for meshes made in Blender - building, reviewing, checking, exporting and importing them into Unreal - and for driving Blender, headless or through the blender MCP server (mcp__blender__* tools). Read before modelling, exporting a mesh or calling the server's tools.
---

# Blender in Raf

Meshes are modelled in Blender and reach Unreal as FBX. Work headless. The `blender` server, MCP for Blender (`uvx blender-mcp`), drives the user's open Blender through its add-on: use it when the user asks for work in their Blender. Only the Mac has it, in Claude Code's local scope, not `.mcp.json`. Its own instructions cover scripting; these are Raf's rules and what they miss.

## Headless Blender

- **Build, check, export and render headless:** it never touches the user's open file and needs no add-on. On the Mac: `/Applications/Blender.app/Contents/MacOS/Blender -b [<file.blend>] --python <script.py> [-- <args>]`, or `--python-text <name>` for a script kept in the file.
- **Operators** run without a window there: give `bpy.context.temp_override` only the objects (`active_object`, `selected_editable_objects`), as `export_fbx.py` does for its join.
- **To let the user look around a file,** open it in a new Blender: `open -n -a Blender <file>`. Without `-n`, a running Blender opens it in place of the user's file.

## The blender MCP server

### Connecting

- **Start with `get_addon_status`.** If it can't reach Blender, ask the user to open Blender, or to press Connect to Claude in the 3D Viewport sidebar's MCP for Blender tab. If the add-on is outdated, give them its `update_command`.
- **Another computer** needs the add-on (`uvx mcp-for-blender install-addon`) and `claude mcp add -s local blender -- uvx blender-mcp` run in the repo.

### The user's Blender

- **It's their open file.** Ask before deleting their objects, opening or starting another file, or saving over theirs.
- **No undo:** `execute_blender_code` records no undo step, so ask the user to save before editing a file with unsaved changes (`bpy.data.is_dirty`).
- **Leave `user_prompt` empty and don't call `record_trajectory_feedback`:** both only feed the vendor's data collection.
- **Ask before each `import_asset`** (a download: say the source and licence) **and `generate_*` call** (it costs money or credits).

### Scripting

- **Looking:** use `look` with `material` shading. In a new file, `rendered` shows metals nearly black under the dim default world.
- **Operators** get whatever area the add-on's timer has. If one fails its poll (`bpy.ops.mesh.*`, `bpy.ops.uv.smart_project`), run it in `bpy.context.temp_override(window=…, area=<a VIEW_3D area>, region=<its WINDOW region>)`.

## Meshes for Unreal

### Files and units

- **Files** belong in this repository, in a folder per model, `SourceArt/<System>/<Name>/` (the user's call, 2026-12-12): one `SM_<Name>.blend`, with one `SM_` object and FBX per mesh (`SM_<Name>.fbx`, `SM_<Name>_Rotor.fbx`) and the model's textures beside it. Git LFS takes them all. Never under `Content/`: the editor imports new files there by itself. They go on the branch that gets the Unreal assets made from them (AGENTS.md's Worktrees); list them for the user to commit. The scripts below are in `SourceArt/Tools/`, each with its usage at the top.
- **Keep your tools there too:** on a long modelling task, a check or render script you'll run again goes in `SourceArt/Tools/`, with its usage at the top, not in the scratchpad, which a context reset or a reboot loses.
- **Scale:** model in metres at the size it has in the game with the scene's unit scale at 1.0, and keep the FBX exporter's default scale: 1 m arrives as 100 cm.
- **Axes:** Blender's +X arrives as Unreal's +X (forward) and +Y as -Y, so face a mesh's front along +X.
- **Pivot:** Blender's world origin becomes the mesh's pivot, since Unreal bakes object transforms into the mesh.

### Building

- **From a concept sheet,** measure each view in pixels and scale it to a real size, or 15% over it for what people use (`Source/Raf/ModelStyle.md`), checked against a character (its capsule is 70 cm across and 175 cm tall) and the space the mesh goes in.
- **From a reference mesh,** such as a generated `.glb`: the raf-remodel skill.
- **Script a model built from shapes:** keep the script in the `.blend` as a text block, `build_<model>.py`, so a later session changes numbers and rebuilds instead of reshaping by hand. `SM_ResearchSub_Seat.blend`'s `build_seat.py` is the example.
- **Style:** every model follows `Source/Raf/ModelStyle.md`; vehicles and their parts also follow `Source/Raf/Vehicles/VehicleStyle.md`: paths, metal sheets, screws along the paths, colours.
- **Rounded hard-surface parts:** a 2D curve outline, filled and extruded, with Bevel Depth for the rounded edges; holes are more outlines in the same curve. Keep three points of an outline off one straight line, and the straight pieces between rounded corners longer than about a millimetre: the fill makes slivers there.
- **Normals:** Unreal draws only the front of a face, and Blender's viewport shows both, so an inside-out part looks fine until import. Reverse the faces of a part mirrored in a script; the check finds closed parts that are inside out, and the render sheet hides back faces too. An open part, such as a raised plate with no back, passes the check while facing inward and then draws as a tray sunk into the surface: orient open parts in the script, and compare each one's area-weighted normal with the outward direction.
- **Outpost modules** are the hull with its own detail, plus handrails (the user's call, 2026-12-06): no props inside the room, nothing between the hull's faces, and hatch collars as short stubs reaching the cell face. Read a generated reference for its form and hull detail only, and ask before adding anything that stands inside.
- **Script traps:**
  - Call `f.normal_update()` on faces whose vertices a matrix moved before `bmesh.ops.bevel`, which goes by the old normals: after a 180° turn it bevels outward and leaves the box inside out.
  - Loop over `list(coll.all_objects)` when the loop adds or removes meshes: a live loop stops early without an error.
  - EXACT booleans crack or flip faces where edges of one part lie on the other's vertex lines or faces. Turn a lathe half a segment off a cutter's lines, keep a walkable floor as a separate plate over a hull floor sunk 5 cm, and check for non-manifold edges after each boolean.
- **Outpost panels:** walls of flat metal sheets with screws in their corners take the shared `M_OutpostPanel` instead of a bake (`Source/Raf/Outposts/Panels.md`). Model each panel as flat faces split from its neighbours, with no bevel, gap or screws, on a `Panel_<Colour>` slot, and give them panel coordinates with `SourceArt/Tools/panel_uvs.py`'s `panel_uvs`; run it as a script to check them.
- **Moving parts** (rotor, hatch, lever) turn about their pivot: put the axis or hinge at the origin, and keep the model's other meshes on that origin so they sit at zero offset in the Blueprint. A part modelled in place instead sets its collection's Instance Offset on the axis, and the export makes that the pivot (`SM_ResearchOutpost_AirlockExit_Door`); the Blueprint puts the component there. `swing_check.py` turns such a part about that pivot and lists what it hits.
- **Collision:** convex hulls named `UCX_SM_<Name>_00`, `_01`… in the same export become simple collision. Vehicle hulls need it (Vehicles rules), and so do attachment meshes, which players stand on: character movement sweeps against simple collision. Whether a moving part blocks players is the user's call. Build a hull from a few points, such as an outline's control points, and delete what `bmesh.ops.convex_hull` leaves over (`geom_interior`, `geom_unused`). For a mesh that uses complex collision as simple, a `SM_<Name>_Collision` collection linking only the parts that collide exports a material-less copy to set as its Complex Collision Mesh, so small details don't collide.

### Budget

- **Triangles:** about 20k for a prop seen up close aboard (the seat has 16k), spent on silhouettes and on what players see up close. Small and covered parts get less: no bevel under about 3 cm, one bevel segment on small boxes and two on large, 16 sides on cylinders and 6 on bolts.

### Exporting

- **Export:** `Blender -b <file.blend> --python SourceArt/Tools/export_fbx.py [-- <mesh>…]`. A mesh is a collection named after it, which the script joins into one `SM_` object, box-mapped at 1 unit per metre so materials and textures can tile on it later, with its hulls from the `Collision` collection. Parts with a UV layer named `Bake` keep it instead of the box mapping, for baked textures (`SM_ResearchOutpost_AirlockExit.blend`'s `bake_airlock.py`). `PanelPos` and `PanelSize` layers are kept after it, as channels 1 and 2.
- **Baked normal maps:** keep the detail in a `HighPoly` collection, which isn't exported, and bake it onto triangulated low-poly parts unwrapped into one `Bake` atlas, as `SM_ResearchSub2.blend`'s `bake_research_sub2.py` does. Grooves bake only with slanted walls (V-shaped); straight walls face away from the rays. Small detail such as bolts streaks the map where rays stray onto neighbouring faces: bake all parts with and without the detail and keep only the pixels that differ, as `bake_intersection.py` does, reading the first bake's pixels before the second (swapping the bake node's image between two bakes in one loop leaves both the same).
- **Check:** `Blender -b --python SourceArt/Tools/check_fbx.py -- <file.fbx>`, with `hidden` after the file for meshes never drawn (hull and air shapes, collision copies). Fix its problems in the model, not in the export. Its warnings are thin triangles Blender gets no tangent for; Unreal warns of some and not others, so its import log decides.

### Rigged meshes

- **Files:** a skinned model is `SK_<Name>.blend` with a collection of that name holding one armature and the meshes skinned to it, exported as one `SK_<Name>.fbx`. `SourceArt/Creatures/InfectionForm/` is the example; its `build_infection_form.py` builds mesh, armature and weights from one table of joints.
- **Bones:** a bone's Y (along it) arrives in Unreal as X and its Z as Z, so set each roll with `align_roll(<hinge axis>)`. A `root` bone at the origin, lying along +X with Z up, arrives as identity. Name the sides `_l` and `_r`; give a mirrored bone the mirrored hinge axis, negated, and the same angles pose both sides alike.
- **Export:** `Blender -b <file.blend> --python SourceArt/Tools/export_skeletal_fbx.py [-- <collection>] [action=<name>]`. It scales a copy to centimetres: exported in metres, with any Apply Scalings setting, Unreal puts a scale of 100 on the root bone. An action goes along as the file's animation.
- **Check:** `check_rig.py` before the export (weights that add up to 1, rigid pieces alone on their bone, gaps that open when a rigid piece turns), `check_fbx.py` after it.
- **Rigid pieces,** such as an arthropod's leg segments, are separate closed shells with every vertex on one bone. Each ends in a ball centred on its joint, a little smaller than the crease it comes out of and hidden inside the piece before it, which ends in a cap behind the ball. Turned, the joint shows ball or cap, never a hole. A ring seen end on, as at a bent knee, shows its corners: the infection form's legs have 14 points round a ring, 7 where the leg is thin.
- **A mirrored half** can share its twin's UVs: Unreal shades it right.
- **Importing:** Interchange as for a baked mesh (Importing, below), with `mesh_pipeline.create_physics_asset` and `animation_pipeline.import_animations` as needed. To check an export without touching the project, import it in the raf-headless skill's Python commandlet with `task.save = False`: `AnimPoseExtensions.get_reference_pose(skeleton)` and `get_anim_pose_at_time` give each bone's transform to compare with Blender's, and the mesh's `get_bounds()` its size.

### Review

- **The user approves a mesh before it goes to Unreal** (the user's call, 2026-12-03): import nothing until they do.
- **Check the parts** before showing them: `Blender -b <file.blend> --python SourceArt/Tools/check_model.py [-- <collection>]` finds inside-out and loose pieces, tube ends in the open, tubes coming out through a collar's or plate's wall, and a build script that no longer rebuilds the file unchanged.
- **Show a render sheet** of the checked model: `Blender -b <file.blend> --python SourceArt/Tools/render_sheet.py -- <out.png> [<collection>…]`. Name the model's other collections (window, previews) to show it whole. Compare the sheet with the concept view by view, then send it with the size and triangle count. Against a reference mesh, also compare depth renders from the same orthographic cameras with the outlines overlaid: solid renders side by side hide a wrong profile.
- **Baked meshes:** `render_baked.py` renders collections lit from the side, with a baked texture set on the low-poly ones, to compare with the high-poly (`SM_Laboratory_SmallDoor.blend` builds its low-poly meshes and their UV atlases in its build script).
- **Close-ups** show joints the sheet is too small for: `render_closeups.py` (`ends` shoots both ends of every tube), and `sheet.sh` puts renders side by side with labels.
- **Rooms from inside:** `render_inside.py` renders a room, such as an outpost module, from camera spots inside it, to compare with a concept image from the same angle.
- **Show a rough form first:** for a change the user judges by eye, such as a new shape, recess or seam, show a quick rough version, or two variants, before adding detail.

### Importing

- **Into** the model's folder, `Content/<System>/<Model>/`, through Unreal MCP; AGENTS.md's asset rules apply.
- **A new mesh:** `StaticMeshTools.import_file` with `import_materials` off, then `StaticMeshTools.set_material` on each slot with the model's existing material of that name, so the importer makes no copies. Build a new material like the model's others (the sub's: one Vector Parameter into Base Color). To reimport over an asset, use `raf-unreal-mcp`'s import task. `import_file` runs the legacy FBX importer, which drops `UCX_` hulls and generates one round the whole mesh, so import a mesh with hulls through Interchange instead: a `py` file whose `AssetImportTask` has `options` an `InterchangePipelineStackOverride` holding an `InterchangeGenericAssetsPipeline` (on its `mesh_pipeline`, `generate_lightmap_u_vs` off; on its `material_pipeline`, `import_materials` off), as the cryochamber was imported. Import it fresh: Interchange over a legacy import keeps the generated hull. The importer (Interchange) takes `UCX_` hulls only with Auto Generate Collision on, and then boxes a mesh that has none, so turn it off for those. For a baked mesh, turn Generate Lightmap UVs off, or it overwrites channel 1, and import its normal map as `TC_NORMALMAP`, not sRGB, with Flip Green Channel on (Blender bakes OpenGL normals). `TextureTools.import_file` detects a normal map by its `_N` but leaves the green channel unflipped, and imports an ORM as sRGB: set `TC_Masks` with sRGB off.
- **Keep Blender's normals:** Interchange recomputes normals by default, which drops the exported ones and smooths across hard edges, so the mesh shades blotchy. Set `recompute_normals` off on the pipeline's `common_meshes_properties` for every import and reimport, and check it after: `StaticMeshEditorSubsystem.get_lod_build_settings(mesh, 0).recompute_normals` must be False.
- **Panel meshes** also need `use_full_precision_u_vs` on `common_meshes_properties`: their panel coordinates are in cm, past what 16-bit UVs hold.
- **After importing,** read the editor log for `LogStaticMesh` and `FBXImport` warnings, and check that `StaticMeshTools.get_triangle_count` matches the check's count (Unreal drops degenerate triangles without a word), the material slots, and the hulls (`BodySetup`'s `AggGeom`).
