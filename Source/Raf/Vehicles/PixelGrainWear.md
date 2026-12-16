# Pixel grain wear

`M_ResearchSub2` wears its paint without textures or UVs, so the wear never repeats and stays fixed to the sub as it moves.

## Parameters

| Parameter | Default | Effect |
| --- | --- | --- |
| `Grain` | 1 | Strength of the pixel grain. 0 turns it off. |
| `GrainSize` | 1 cm | Size of one grain pixel. |
| `Grime` | 0.4 | Strength of the broad, soft darkening. 0 turns it off. |

## How it works

- **Grain:** the mesh's local position is cut into `GrainSize` cubes. Each cube gets one random value from a hash, which shifts the paint's shade by up to ±20% and raises its roughness by up to 0.25.
  - Each surface uses only the two axes it lies along, dropping the axis it faces most. Otherwise flat faces square to an axis sit on a cube boundary and flicker as the camera moves.
  - The grain fades out where one screen pixel covers a cube, so it doesn't shimmer at a distance.
- **Grime:** a low-frequency gradient noise (about 25 cm features) darkens the paint by up to half of `Grime` and roughens it a little.
- **Roughness only rises, and never on metal.** Roughness near 0.4 switches Lumen's traced reflections on and off, which shows up as crackle.

`M_ResearchOutpost_AirlockExit` (`Content/Outposts/ResearchOutpost/AirlockExit/`) holds a copy of the graph on top of its baked textures, `M_ResearchOutpost_Intersection` another on top of its `Color`, `Metallic` and `Roughness` parameters, and `M_OutpostPanel` (`Content/Outposts/Panel/`) one more on top of its panels: change all four together.
