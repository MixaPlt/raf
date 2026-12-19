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

## Creatures

A creature's limbs are fused into the reference's skin, so they are rebuilt over it as separate parts and the body is what is left. `SourceArt/Creatures/InfectionForm/build_infection_form.py` is the example; `SourceArt/Tools/limbs.py` reads the reference. The raf-blender skill's Rigged meshes covers bones, export and checks.

- **Weld first:** `prepare_reference.py ... weld`. The tools walk the skin, and a glTF splits it along UV seams.
- **Thickness finds the limbs:** the distance from each vertex to the opposite wall tells limbs (a leg's walls were 27 mm apart) from the body (over 100 mm). The distance over the skin from the thick body then peaks at every tip, and shows which limbs fork off others (`limbs.Skin`, `limbs.Tips`).
- **A crease loop is a joint:** where a rigid segment comes out of the next one's collar, the skin has a ring of sharp concave curvature. Its centre is the pivot (`Skin.crease_loops`).
- **Parts are rings on the reference:** rays from a limb's centre line, square to it, give rings of points on the skin; thinned to a tolerance they are the low-poly tube (`limbs.Tube`, `thin_rings`). Fill a ring's missing points by radius, not position, or two rings share a point. Keep each point within 0.7 to 1.4 times its ring's median radius: where roots are fused, rings come out lopsided.
- **The body** is the reference with each limb cut off at its root ring's plane and the hole capped, voxel-remeshed at 1.5 mm into one clean skin, then decimated. Cut by flood fill from the limb's tip: a curved limb crosses its own root plane again.
- **A stump ends in its limb's first ring:** cut the body's stump by a plane a little below the ring, take its top off and join the cut to the ring's own points (`socket` in the build script). A limb laid over its stump meets it in a ragged line, since the two skins nearly coincide. Where no plane cuts a stump cleanly, as among the mouth's crowded roots, the limb's tube goes straight on under the body's skin.
- **The body's UVs:** islands by which way faces face, unwrapped angle-based. An island that folds over itself, as under the carapace's overhanging rim, shares texels between its layers: split it between the two faces that overlap most and unwrap again (`folds` and `split`).
- **Bake only the reference's shape,** as a normal map: its textures hold painted light. Start the map flat and bake without clearing, so a ray that meets nothing leaves no black. Flatten normals turned more than 75° from the surface, faces hidden in joints, and small or smooth parts crowded together: their rays meet whatever is near. Delete from the reference what the model leaves out, or it is baked onto the skin under it.
- **Mirror** the left half when the reference is nearly symmetric (this one's sides differed by 1-3 mm): one table of joints, half the texture.
- **A generated reference fuses things:** two hooks came as loops joined to the belly. Copies of a good neighbour took their place.

## Polishing

- **Fix details, not similarity:** once the forms match, polishing is about pieces that fit (the user's call, 2026-12-08).
- **Don't copy the reference's flaws:** where the user calls a part poorly done in the reference, design it yourself.
