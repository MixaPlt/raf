---
paths:
  - "Source/Raf/Swimming/**"
---

# Swimming

- **Planned, not built yet:** the README has the plan. A level with a world generator is water outside its air volumes, and characters swim there with the engine's `MOVE_Swimming`.
- **The user's calls (2026-11-18):**
  - No sea surface: players can't reach it.
  - Air volumes are submarine segments, of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside.
  - Openings (2026-11-24): there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends.
  - Swimmers go where the camera looks, move up and down with Jump and Crouch (2026-11-24), stop within about a meter when they let go (2026-11-24), and hang still when idle. Nothing for now outside a moving submarine.
  - Flooding (segments that drown, so players inside must swim) is context only: not part of the plan.
  - Drops (2026-11-24) aren't part of the plan: they behave in water as in air.
  - `IsInWater` (2026-11-24) answers only yes or no. A feature that needs more gets a function of its own.
