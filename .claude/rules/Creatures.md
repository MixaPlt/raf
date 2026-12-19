---
paths:
  - "Source/Raf/Creatures/**"
  - "SourceArt/Creatures/**"
  - "Config/DefaultEngine.ini"
---

# Creatures

- **The user's calls:** the infection form is 45 cm across the legs and white until painted (2026-12-18). Its antennae search procedurally, at random, trying to detect a host; its front tentacles search more actively, and its abdomen breathes (2026-12-19). It follows players and leaps at them when close enough, at 4 m/s, starting in the toilet room next to the cryo lab; a hit is only reported until players have health (2026-12-19).
- **The AI runs on the server:** `ARafCreatureAIController` exists only there and moves the creature, and clients see it through the character's replicated movement. State clients need replicates from the creature or its components.
- **Logic in C++:** the controller's `Tick` decides and components act (`URafCreatureLeapComponent`), with tunables on the creature and its components. A Behavior Tree or StateTree asset can't be read in a diff or edited through Unreal MCP; StateTree is the way up once creatures outgrow this.
- **Procedural animation only looks:** `URafCreatureAnimInstance` runs on every machine that shows the creature and replicates nothing. Keep gameplay state out of it.
- **Navigation:** one agent, `Creature` (`Config/DefaultEngine.ini`), on a navmesh the server builds in play (Dynamic), inside Nav Mesh Bounds Volumes: `Lvl_WorldGenTest` has one around the test outpost. What moves with a vehicle or lies loose stays out of it (Can Ever Affect Navigation off), as terrain chunks, vehicles, props and drops do. A much bigger creature needs an agent of its own.
- **Spawning:** a Raf Creature Spawn in a module's Blueprint spawns its creature on the server at play. Creatures aren't saved.
- **Searching limbs and the breathing bone are named by bone** in the anim blueprint's Class Defaults. Renaming those bones in `build_infection_form.py` breaks them, with only a warning in `LogRaf`.
- **The search and breathing go on top of the anim graph's whole pose**, in the proxy's `Evaluate_WithRoot`; clips such as a walk go in the anim blueprint's graph.
