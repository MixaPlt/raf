---
name: raf-blender-mcp
description: Raf's rules for the blender MCP server (mcp__blender__* tools) and for meshes made in Blender. Read before calling its tools.
---

# Blender MCP in Raf

The `blender` server is MCP for Blender (`uvx blender-mcp`), driving the user's open Blender through its add-on. Only the Mac has it, in Claude Code's local scope, not `.mcp.json`. Its own instructions cover scripting; these are Raf's rules and what they miss.

## Connecting

- **Start with `get_addon_status`.** If it can't reach Blender, ask the user to open Blender, or to press Connect to Claude in the 3D Viewport sidebar's MCP for Blender tab. If the add-on is outdated, give them its `update_command`.
- **Another computer** needs the add-on (`uvx mcp-for-blender install-addon`) and `claude mcp add -s local blender -- uvx blender-mcp` run in the repo.

## The user's Blender

- **It's their open file.** Ask before deleting their objects, opening or starting another file, or saving over theirs.
- **No undo:** `execute_blender_code` records no undo step, so ask the user to save before editing a file with unsaved changes (`bpy.data.is_dirty`).
- **Leave `user_prompt` empty and don't call `record_trajectory_feedback`:** both only feed the vendor's data collection.
- **Ask before each `import_asset`** (a download: say the source and licence) **and `generate_*` call** (it costs money or credits).

## Scripting

- **Looking:** use `look` with `material` shading. In a new file, `rendered` shows metals nearly black under the dim default world.
- **Operators** get whatever area the add-on's timer has. If one fails its poll (`bpy.ops.mesh.*`, `bpy.ops.uv.smart_project`), run it in `bpy.context.temp_override(window=…, area=<a VIEW_3D area>, region=<its WINDOW region>)`.

## Meshes for Unreal

- **Files** belong in this repository, in `SourceArt/<System>/` at its root: one `SM_<Name>.blend` per model, with one `SM_` object and FBX per mesh beside it (`SM_<Name>.fbx`, `SM_<Name>_Rotor.fbx`). Git LFS takes both. Never under `Content/`: the editor imports new files there by itself. They go on the branch that gets the Unreal assets made from them (AGENTS.md's Worktrees); list them for the user to commit.
- **Re-export:** keep the export script in the `.blend` as a text block, `export_fbx.py`, so later sessions export the same way. A mesh built from several objects keeps them in a collection named after the mesh, which the script joins into its `SM_` object. Meshes made from primitives have no UVs: `SM_ResearchSub_Seat.blend`'s script box-maps the joined mesh, and runs headless with `Blender -b <file> --python-text export_fbx.py`. Keep three points of a filled curve's outline off one straight line, and corners' straight pieces longer than about a millimetre: the fill makes slivers there, and Unreal warns of nearly zero tangents.
- **Scale:** model in metres at real size with the scene's unit scale at 1.0, and keep the FBX exporter's default scale: 1 m arrives as 100 cm.
- **Axes:** Blender's +X arrives as Unreal's +X (forward) and +Y as -Y, so face a mesh's front along +X.
- **Pivot:** Blender's world origin becomes the mesh's pivot, since Unreal bakes object transforms into the mesh.
- **Normals:** Unreal draws only the front of a face, and Blender's viewport shows both, so an inside-out part looks fine until import. Reverse the faces of a part mirrored in a script, and before export check that every closed part has a positive signed volume.
- **Moving parts** (rotor, hatch, lever) turn about their pivot: put the axis or hinge at the origin, and keep the model's other meshes on that origin so they sit at zero offset in the Blueprint.
- **Collision:** convex hulls named `UCX_SM_<Name>_00`, `_01`… in the same export become simple collision. Vehicle hulls need it (Vehicles rules), and so do attachment meshes, which players stand on: character movement sweeps against simple collision. Whether a moving part blocks players is the user's call. For a mesh that uses complex collision as simple, a `SM_<Name>_Collision` collection linking only the parts that collide exports a material-less copy to set as its Complex Collision Mesh, so small details don't collide.
- **Import** through Unreal MCP into the model's folder, `Content/<System>/<Model>/`; AGENTS.md's asset rules apply.
