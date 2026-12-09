---
name: raf-remodel
description: Remodelling a reference mesh, such as a generated .glb, as a scripted Blender model in Raf - placing the reference, comparing depth, sections and close-ups against it, tracing its cables, and polishing the joints. Use with raf-blender before remodelling from a reference mesh.
---

# Remodelling from a reference

A generated reference is one fused surface, so copying it means a scripted remodel (the raf-blender skill's build script), not splitting the mesh. The tools are in `SourceArt/Tools/`, each with its usage at the top; run them headless.

## The reference

- **Place it** with `prepare_reference.py`: one `Reference` object, front along +X, standing on z = 0, at its real size (check it against the character's 70 × 180 cm capsule). It bakes a glTF texture transform into the UVs; without that, Workbench draws the texture scrambled.
- **Keep it out of the repo:** generated meshes run to hundreds of megabytes. Compare in a copy of the reference's file with the model's collection appended.

## Comparing

- **Depth:** `compare_depth.py` renders both from the same orthographic cameras and colours where the model stands in front of the reference or behind it. Solid renders side by side hid a hull 4% too slim and a wrong nose profile.
- **Numbers:** `sections.py` draws the reference in black and the model in red on a 1 cm grid. Cut several stations along each part and each cable bundle.
- **Details:** the user judges details, not the overall match. A pass with about 70% of the depth within 6 mm was "not nearly close": wires led nowhere and a box had another form. Render the same `render_closeups.py` shots of the reference (with `texture`, to tell cables apart by colour) and of the model, region by region.
- **A second look:** a fresh subagent given both meshes, not your notes, found 25 differences a finished pass had missed: cables on the wrong connectors, parts 5 cm off, wrong counts of slats and bolts.

## Cables

- **Trace before modelling:** `trace_tube.py` follows each cable, hose and handle through the reference and prints its route and width. Cables modelled by eye came out 1.5 to 1.7 times too thin and ran to the wrong ends. Find both ends' connectors first.
- **Ends go into sockets** (`Source/Raf/ModelStyle.md`): run a tube's last stretch straight along its socket's axis through the socket's depth, make the mouth at least 3 mm wider than the tube, build bands square to the evaluated curve, and give a clamp's bands one axis. `check_model.py`'s `ends` and `pierce` checks find what breaks this.

## Polishing

- **Fix details, not similarity:** once the forms match, polishing is about pieces that fit (the user's call, 2026-12-08).
- **Don't copy the reference's flaws:** where the user calls a part poorly done in the reference, design it yourself.
