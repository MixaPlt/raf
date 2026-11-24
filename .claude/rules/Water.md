---
paths:
  - "Source/Raf/Water/**"
---

# Water

- **Planned, not built yet:** the README has the plan. Air is declared by a Raf Air Volume on each submarine segment and room, a level with a world generator is water everywhere else, and characters swim there with the engine's `MOVE_Swimming`.
- **The user's calls:**
  - No sea surface: players can't reach it (2026-11-18).
  - Air volumes are submarine segments, of any shape, not only boxes, and rooms in structures. Players walk inside them and swim outside (2026-11-18).
  - Air volumes are for more than swimming: other features will use them (2026-11-24).
  - Flooding (segments that fill with water, so players inside must swim) comes later, and must fit without redoing this. It isn't part of the plan (2026-11-24).
  - Openings: there will be airlocks that fill with water when opened. For now, players just change between walking and swimming where the air ends (2026-11-24).
  - Swimmers go where the camera looks (2026-11-18), move up and down with Jump and Crouch (2026-11-24), stop within about a meter when they let go (2026-11-24), and hang still when idle (2026-11-18). Nothing for now outside a moving submarine (2026-11-18).
  - Drops aren't part of the plan: they behave in water as in air (2026-11-24).
  - `IsInWater` answers only yes or no. A feature that needs more gets a function of its own (2026-11-24).
