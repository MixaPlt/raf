---
paths:
  - "Source/Raf/Creatures/**"
  - "SourceArt/Creatures/**"
---

# Creatures

- **The user's calls:** the infection form is 45 cm across the legs and white until painted (2026-12-18). Its antennae search procedurally, at random, trying to detect a host; its front tentacles search more actively, and its abdomen breathes (2026-12-19).
- **Procedural animation only looks:** `URafCreatureAnimInstance` runs on every machine that shows the creature and replicates nothing. Keep gameplay state out of it.
- **Searching limbs and the breathing bone are named by bone** in the anim blueprint's Class Defaults. Renaming those bones in `build_infection_form.py` breaks them, with only a warning in `LogRaf`.
- **The search and breathing go on top of the anim graph's whole pose**, in the proxy's `Evaluate_WithRoot`; clips such as a walk go in the anim blueprint's graph.
