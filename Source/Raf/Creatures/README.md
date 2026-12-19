# Creatures

Creatures, their AI and their procedural animation. The first is the infection form: it waits in the research outpost's toilet room, chases the players it sees and leaps at them, while its feelers, antennae and front tentacles wave about trying to find a host and its abdomen breathes.

## The user's calls

- **The infection form** is 45 cm across the legs, and white until it is painted (2026-12-18).
- **Its antennae search procedurally** (2026-12-19): they move at random, trying to detect a host. Its front tentacles search the same way, more actively, and its abdomen breathes, to look more alive.
- **Its AI** (2026-12-19): it follows players and leaps at them when close enough. It starts in the toilet room next to the cryo lab. It chases at 4 m/s, a bit slower than players walk. A leap that hits a player is only reported for now, until players have health.

## Files

| File | What it is |
|---|---|
| `RafCreature` | `ARafCreature`, the abstract base of creatures' Blueprints: a character with its senses' tunables and a leap. |
| `RafCreatureAIController` | `ARafCreatureAIController`, a creature's brain on the server: sight, the player to go after, following and leaping. |
| `RafCreatureLeapComponent` | `URafCreatureLeapComponent` ("Raf Creature Leap"): winds up, leaps in an arc at a player and reports a hit. |
| `RafCreatureSpawnComponent` | `URafCreatureSpawnComponent` ("Raf Creature Spawn"): where a creature starts; the server spawns it there at play. |
| `RafCreatureAnimInstance` | `URafCreatureAnimInstance`, the abstract base of creatures' anim blueprints: the anim graph's pose with searching limbs and breathing on top, and their tunables; `FRafSearchingLimb` names a searching limb. `FRafCreatureAnimInstanceProxy` moves them. |

Elsewhere:

| File | What it is |
|---|---|
| `Content/Creatures/BP_InfectionForm` | The infection form: `SK_InfectionForm` with `ABP_InfectionForm`, and its capsule, speed, senses and leap. |
| `Content/Creatures/InfectionForm/` | `SK_InfectionForm` and its skeleton; `M_InfectionForm`, white with the baked normal map `T_InfectionForm_N`; `ABP_InfectionForm`, whose feelers, antennae and front tentacles search and whose abdomen breathes. |
| `Content/Outposts/ResearchOutpost/BP_ResearchOutpost_ToiletRoom` | Its `CreatureSpawn` starts the infection form in the toilet room. |
| `Content/World/Lvl_WorldGenTest` | A Nav Mesh Bounds Volume around the test outpost, where creatures find their way. |
| `Config/DefaultEngine.ini` | Navigation: the `Creature` agent, and a navmesh built in play. |
| `SourceArt/Creatures/InfectionForm/` | The model's source: build script, `.blend` and FBX (the raf-blender and raf-remodel skills). |

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Spawns creatures, runs their controllers (sight, following, leaping), moves them, and builds the navmesh. |
| Every machine | Shows each creature where its replicated movement puts it, leaps included, and animates it on its own. |
| Clients | Get creatures through replication, late joiners included. Nothing else about them replicates. |

### The brain

- **Sight:** AI Perception's sight, from 10 cm over the creature's center (`BaseEyeHeight`), `SightRadius` far and `SightAngle` to each side of its facing, blocked by whatever blocks Visibility. It keeps seeing a player out to `LoseSightRadius`.
- **Whom it goes after:** the player it chases while it still sees them, else the nearest player it sees. Other creatures and pawns no player controls don't count.
- **Following:** it walks after them along the navmesh, as close as the navmesh gets, facing where it walks.
- **Losing them:** it goes where it last saw them and waits there, its limbs still searching.
- **Why C++:** the logic is three states in `Tick`, reviewed in the diff and tuned as properties. A Behavior Tree or StateTree would be an asset that diffs don't show and that Unreal MCP can't edit (its StateTree tools only read). StateTree is the way up when creatures get more behaviors.

### The leap

- **When:** the player is within `Range` with a clear line to them, and the creature stands on the ground, rested.
- **Windup:** it stops and turns to the player for `WindupTime`, the tell players can dodge.
- **Arc:** it jumps to rise `ArcHeight` over the higher of its start and its aim, aiming at the player's center, ahead of them by `Lead` of the flight, and no farther across than `Range`. Nothing steers it in the air.
- **Hit:** the first player its capsule, grown by `HitReach`, touches in the air. The server logs `<creature>'s leap hit <player>` to `LogRaf` and broadcasts `OnLeapHit`; nothing happens to the player yet.
- **After:** it lands without sliding, stays still for `RecoverTime`, and leaps again no sooner than `Cooldown` after that.

### Navigation

- **One agent,** `Creature`: 20 cm radius, 40 cm high, 15 cm steps, on 10 cm cells.
- **Built in play:** outposts' parts spawn in play, so the navmesh is Dynamic: the server builds it as parts appear and rebuilds where doors move. A closed door cuts it, and a creature after a player behind one waits at the door.
- **Where:** only inside Nav Mesh Bounds Volumes, and only on what can affect navigation: terrain, vehicles, attachments, props, drops and characters don't. Clients build none.

### Spawning

The server spawns a Raf Creature Spawn's creature standing on it, facing its X, when its actor begins play. Creatures aren't saved, so every load puts the infection form back in the toilet room.

### Animation

- **Only looks:** every machine that shows a creature runs its own anim instance, and nothing replicates, so each machine sees its own search. It runs only while the creature is on screen.
- **A searching limb** is a first bone and the chain after it, while each bone has one child. It picks a random direction, up to `SearchBend` in its own plane (about each bone's Z) and `SearchSwing` across it (about Y), gets there in `MoveTimeMin` to `MoveTimeMax`, holds it `HoldTimeMin` to `HoldTimeMax`, then picks another. A limb's `Activity` divides its times and speeds up its twitch.
- **Along the limb,** each bone takes an equal share of the bend through a critically damped spring, and each bone further out follows `TipLag` later, so the tip trails. Perlin noise adds a twitch, `TwitchAngle` at the tip and less toward the root.
- **Breathing:** the `BreathingBone` swells by up to `BreathSwell` across its length and turns by `BreathLift` about its Z, `BreathRate` times a second; the bones after it follow. Each creature starts at a random point in its breath.
- **On top of the graph:** the proxy evaluates the anim graph, or the reference pose when it has none, then turns the limbs' bones and the breathing bone. A walk or other clips go in the anim blueprint's graph; the search goes on top of them.

## Making content

- **A creature:** a Blueprint with parent **Raf Creature** in `Content/Creatures/`, its model's assets in a folder named after it beside it. Set the Mesh's skeletal mesh, Anim Class and offset, so its feet touch the capsule's bottom and its head faces X; the capsule; Character Movement's Max Walk Speed; Senses; and Leap's tunables. A creature much bigger than 20 cm across needs an agent of its own in Project Settings > Navigation System > Supported Agents.
- **Where it starts:** add a **Raf Creature Spawn** on the floor of a module's Blueprint, Static like the module's other components, its X toward where the creature should face, and set **Creature Class**.
- **Navigation in a level:** a Nav Mesh Bounds Volume around the outposts placed in it. The editor adds `RecastNavMesh-Creature` beside it.
- **A creature's anim blueprint:** parent class `RafCreatureAnimInstance`, its mesh's skeleton. In Class Defaults, Search lists the searching limbs, each a first bone and its activity (the infection form's `feeler_01_*` and `antenna_01_*` at 1, `tentacle_a_01_*`, `tentacle_b_01_*` and `tentacle_c_01_*` at 2), and holds the tunables. Breathing names the breathing bone (its `abdomen_01`). A bone the mesh doesn't have logs a warning to `LogRaf`.
- **A skeletal mesh** comes from Blender as the raf-blender skill's Rigged meshes says; import it with Interchange, without materials or animations.

## Testing

- **Preview:** open `ABP_InfectionForm`; its viewport shows the feelers, antennae and front tentacles searching and the abdomen breathing.
- **In PIE,** in `Lvl_WorldGenTest`, as a listen server with 2 players, in a fresh world (untick Editor Preferences > General > Raf Save > Save In PIE). Walk both players to the cryo lab's entrance; the toilet room is behind the double door beside it.
  - With the door closed, the infection form stays inside. Open it: on the floor inside, facing the door, it comes for the nearer player at a brisk walk, its legs still and its limbs searching, the same in both windows.
  - Stand still: within 3 m it stops for a moment, turns to the player and leaps at their chest. The host's `LogRaf` shows `[host] BP_InfectionForm_C_…'s leap hit BP_Character_C_…`, once. It stays put a moment after landing, then follows again, and leaps no sooner than 2 s later.
  - Sidestep during the pause: the leap misses, with no log line.
  - Keep walking away: it falls behind. Go through a door and close it: it goes to where it last saw you and waits.
  - With the other player in sight when the first goes out of sight, it turns to the other.
  - A client joining late sees it where it is. After the host reloads the world, it's back in the toilet room.
- **Seeing its mind,** on the host: `show Navigation` draws the navmesh, and the Gameplay Debugger (the `'` key) shows a creature's path and what its sight sees.

## Not done yet

- **Animation:** no walk, windup, leap or landing clips, so its legs stay still as it moves.
- **A hit does nothing** to the player: that waits for health, or infection.
- **Saving:** creatures aren't saved.
- **Navigation** exists only in `Lvl_WorldGenTest`'s volume, so generated outposts have none, and only on floors: the infection form doesn't climb walls or ceilings.
- **Vehicles and water:** it doesn't ride vehicles (Vehicles' rules have what a new pawn needs) or swim, and there's no AI navigation aboard vehicles.
- **Players can't hurt it,** and nothing makes it flee or give up.
- No physics asset or LODs.
