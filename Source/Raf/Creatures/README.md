# Creatures

Creatures and their procedural animation. The first is the infection form, whose feelers, antennae and front tentacles wave about trying to find a host while its abdomen breathes.

## The user's calls

- **The infection form** is 45 cm across the legs, and white until it is painted (2026-12-18).
- **Its antennae search procedurally** (2026-12-19): they move at random, trying to detect a host. Its front tentacles search the same way, more actively, and its abdomen breathes, to look more alive.

## Files

| File | What it is |
|---|---|
| `RafCreatureAnimInstance` | `URafCreatureAnimInstance`, the abstract base of creatures' anim blueprints: the anim graph's pose with searching limbs and breathing on top, and their tunables; `FRafSearchingLimb` names a searching limb. `FRafCreatureAnimInstanceProxy` moves them. |

Elsewhere:

| File | What it is |
|---|---|
| `Content/Creatures/InfectionForm/` | `SK_InfectionForm` and its skeleton; `M_InfectionForm`, white with the baked normal map `T_InfectionForm_N`; `ABP_InfectionForm`, whose feelers, antennae and front tentacles search and whose abdomen breathes. |
| `SourceArt/Creatures/InfectionForm/` | The model's source: build script, `.blend` and FBX (the raf-blender and raf-remodel skills). |

## How it works

- **Only looks:** every machine that shows a creature runs its own anim instance, and nothing replicates, so each machine sees its own search.
- **A searching limb** is a first bone and the chain after it, while each bone has one child. It picks a random direction, up to `SearchBend` in its own plane (about each bone's Z) and `SearchSwing` across it (about Y), gets there in `MoveTimeMin` to `MoveTimeMax`, holds it `HoldTimeMin` to `HoldTimeMax`, then picks another. A limb's `Activity` divides its times and speeds up its twitch.
- **Along the limb,** each bone takes an equal share of the bend through a critically damped spring, and each bone further out follows `TipLag` later, so the tip trails. Perlin noise adds a twitch, `TwitchAngle` at the tip and less toward the root.
- **Breathing:** the `BreathingBone` swells by up to `BreathSwell` across its length and turns by `BreathLift` about its Z, `BreathRate` times a second; the bones after it follow. Each creature starts at a random point in its breath.
- **On top of the graph:** the proxy evaluates the anim graph, or the reference pose when it has none, then turns the limbs' bones and the breathing bone. A walk or other clips go in the anim blueprint's graph; the search goes on top of them.

## Making content

- **A creature's anim blueprint:** parent class `RafCreatureAnimInstance`, its mesh's skeleton. In Class Defaults, Search lists the searching limbs, each a first bone and its activity (the infection form's `feeler_01_*` and `antenna_01_*` at 1, `tentacle_a_01_*`, `tentacle_b_01_*` and `tentacle_c_01_*` at 2), and holds the tunables. Breathing names the breathing bone (its `abdomen_01`). A bone the mesh doesn't have logs a warning to `LogRaf`.
- **A skeletal mesh** comes from Blender as the raf-blender skill's Rigged meshes says; import it with Interchange, without materials or animations.

## Testing

- **Preview:** open `ABP_InfectionForm`; its viewport shows the feelers, antennae and front tentacles searching and the abdomen breathing.
- **In PIE:** drag `SK_InfectionForm` into a level, set its Animation Mode to Use Animation Blueprint and Anim Class to `ABP_InfectionForm`, then Play As Listen Server with 2 players. Both see its limbs search and its abdomen breathe, each machine differently.

## Not done yet

- The creature has no actor, movement, AI or senses: nothing detects a host yet, and the search and breathing never stop.
- No walk or other clips, no physics asset, no LODs.
