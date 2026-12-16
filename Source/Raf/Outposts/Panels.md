# Panelled walls

One material for any outpost wall of flat metal sheets with a screw in each corner, so hulls don't bake that detail themselves (the user's calls, 2026-12-16): domed bolts on washers, a thin dark gap at the seams, a slight shade per panel, and more screws spaced along long edges.

## Assets

In `Content/Outposts/Panel/`, sources in `SourceArt/World/Outpost_Panel/`:
- `M_OutpostPanel` and its instances `MI_OutpostPanel_White` and `MI_OutpostPanel_Grey`.
- `T_OutpostPanel_Corner_N` and `_M`: one panel corner, 16 cm square, baked by `bake_panel_corner.py` in `SM_Outpost_Panel.blend`. The sheet's edge has a 2 cm 45° chamfer and a 3 mm seam strip, and the screw is the intersection's bolt at 0.8 scale (2.1 cm washer), 8 cm in from both edges. `_M` holds occlusion (R), the seam (G) and the screw (B). Both are clamped and unflipped: the material reads +Y as up the panel, as Blender baked it.
- `SM_Outpost_PanelTest`, a test wall of six panels (`build_panel_test.py` in the same `.blend`).

## How it works

- **Panel coordinates:** a panel's faces carry `PanelPos`, the point's position in the panel in cm from its lower-left corner, on UV channel 1, and `PanelSize`, its width and height in cm, on channel 2.
- **Corners:** the material measures the distance to the nearest edge on each axis and reads the corner tile there, mirrored on the far half of the panel with the normal's X or Y flipped to match. Past the tile it clamps to the tile's edge, which holds only the edge's profile. So screws keep their size and inset on any rectangle.
- **Edge screws:** along an edge longer than the tile, screws stand evenly spaced near `ScrewSpacing` (60 cm) between the corner screws.
- **Axes:** the panel's axes come from how `PanelPos` changes across the screen (`PanelFrame`), not from UV channel 0, so the normal is in world space (Tangent Space Normal off).
- **Shade:** each panel's centre gives it a random value, which shifts its colour by up to `PanelVariation` (4%) and raises its roughness a little.
- **On top:** the pixel grain wear, a copy of `M_ResearchOutpost_Intersection`'s (`Source/Raf/Vehicles/PixelGrainWear.md`).
- **Parameters:** `Color`, `Metallic` and `Roughness` for the paint; `ScrewColor`, `ScrewMetallic` and `ScrewRoughness`; `SeamRoughness`; `ScrewSpacing`; `PanelVariation`; and the grain's.

## Making content

A hull's build script (raf-blender's Outpost panels):
1. Builds each panel as flat faces with no modelled bevel, gap or screws, split from its neighbours at the border, on a material slot named `Panel_<Colour>` (`Panel_White`).
2. Calls `panel_uvs(bm, faces, origin, u, v, (width, height))` from `SourceArt/Tools/panel_uvs.py`, with the panel's lower-left corner and its axes seen from the front.
3. Is checked with `Blender -b <file.blend> --python SourceArt/Tools/panel_uvs.py`, and exported with `export_fbx.py`, which keeps both layers.

Import it through Interchange with `use_full_precision_u_vs` and Recompute Normals off and Generate Lightmap UVs off on its pipeline, then set `MI_OutpostPanel_<Colour>` (or a new instance) on each `Panel_` slot. The import stores V as 1 − v; the material flips it back.

## Testing

`SM_Outpost_PanelTest` with each instance, lit from several sides: every screw of a panel shades alike, and the bevel facing the light is the bright one.

## Not done yet

- Rectangles only, and detail in the normal map only (no silhouette). Vents, grates, labels and window frames stay geometry or their own bake.
- The existing modules keep their own bakes.
