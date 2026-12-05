# Vehicle style

How vehicles and the parts mounted on them look. `SM_ResearchSub2` and `SM_DuctedThruster` are the models: copy their numbers from `build_research_sub2.py` and `build_ducted_thruster.py`.

## Paths

Paths are the grooves that split a surface into metal sheets.

- **Shape:** a V-groove, so its walls bake into the normal map. 2 cm wide and 9 mm deep on a hull; 8 mm wide and 4 mm deep on a part about a metre across.
- **Where:** rings round a round body, and straight lines along it between rings. A part gets a ring near each end (8 cm in on the ducted thruster).
- **Ends:** a path ends on another path or on an edge, never in the middle of a sheet.
- **Facets:** keep a lengthwise path clear of the mesh's facet edges, so it cuts no thin strip off a facet.

## Metal sheets

Every surface between paths reads as one sheet of metal.

- **Paint:** one colour per sheet. Colours change only at a path, and the path goes with the darker side.
- **Raised sheets:** plates and covers stand 1 to 2.2 cm off the surface under them, boxes 4.5 cm, each with a screw in every corner.
- **Parts bolted through a sheet** show a plate on the other side, as the ducted thruster's arms do on the duct's outside.

## Screws along paths

Screws follow the paths: they show what holds each sheet down.

- **Rows:** one row beside each path, 3.5 cm from its middle. On a hull they are 20 cm apart; a part gets a set number evenly round it (8 on the ducted thruster's duct).
- **Gaps:** leave a screw out where a fitting, a plate or another path covers its place.
- **Heads:**

| Head | Size | Where |
| --- | --- | --- |
| Rivet, round | 2.4 cm across, 9 mm high | Rows on a hull. Takes the paint under it. |
| Screw, round | 4.4 cm across, 1.8 cm high | Frames and fittings on a hull. |
| Screw, round, steel | 2.4 cm across, 6 mm high | Feet, plates and boxes on a part. |
| Screw, sunk, steel | 3 cm across in a 3.4 cm hole 8 mm deep, with a hex socket | A part's casing. |

## Colours and wear

| Colour | Base colour | Metallic | Roughness |
| --- | --- | --- | --- |
| Yellow | 0.94, 0.48, 0.003 | 0.1 | 0.5 |
| Charcoal | 0.063, 0.078, 0.098 | 0.3 | 0.55 |
| Light grey | 0.753, 0.761, 0.791 | 0.2 | 0.5 |
| Black | 0.02, 0.02, 0.022 | 0 | 0.6 |
| Steel | 0.55, 0.55, 0.56 | 1 | 0.35 |

Materials are instances of `M_ResearchSub2` with `Grain` 0.5 and `Grime` 0.2 (the user's call, 2026-12-05; see `PixelGrainWear.md`).

## Building it

- **Paths and screws are high-poly only,** baked into the mesh's normal map (the raf-blender skill). The low-poly keeps the plain surface.
- **A steel screw on paint** keeps a flat disc in the low-poly, with the steel material, and takes its hole, head and socket from the map.
- **Screws on steel** (feet, plates, boxes) may stay as geometry.
