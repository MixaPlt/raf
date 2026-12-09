# Save

The world save: the host's world keeps its state between sessions. Vehicles stay where they flew, with their engines and doors as they were, dropped items stay where they fell, picked-up ones stay gone, and every player who comes back gets their place and inventories back, aboard their vehicle if they were on one. It works for a listen server and its clients: only the host reads and writes the save (the user's call, 2026-11-08), and clients get the restored world through replication, like late joiners.

## Files

| File | What it is |
|---|---|
| `RafSaveSubsystem` | `URafSaveSubsystem`, a game instance subsystem: opens a world, restores it, keeps player records, gathers the world and writes the file. `ARafGameMode` drives it. |
| `RafSaveComponent` | `URafSaveComponent` ("Raf Save"): put it on an actor to save that actor with the world. `ARafVehicle` and `ARafItemDrop` have one as `Save`, and so does `ARafWorldGenerator`, without its transform, for the megastructures' state. |
| `RafSaveable` | `IRafSaveable`, with `OnRafLoaded`: the hook objects use to react after the save restored their fields. |
| `RafWorldSaveGame` | `URafWorldSaveGame`, the save object (a `USaveGame`), and the functions that write and read an object's SaveGame fields. |
| `RafSaveTypes` | The records in it: `FRafSaveId`, `FRafSavedActor`, `FRafSavedObject`, `FRafSavedPlayer`, `FRafWorldInfo` (what the main menu shows about a world), and `ERafSaveVersion`. |
| `RafSaveSettings` | Project Settings > Game > Raf Save: how long restored players and drops wait for generated terrain. |
| `RafSaveEditorSettings` | Editor Preferences > General > Raf Save: whether PIE continues each map's own world, per user. |
| `RafSaveDebug.cpp` | `raf.Save.Debug`, `raf.Save.Now`, `raf.Save.Info` and the editor's `raf.Save.DeletePIEWorld`. Not in shipping builds. |

Two classes elsewhere belong to it:
- `Source/Raf/RafLocalPlayer` (`URafLocalPlayer`) sends a test player key at login in development builds (see "Players").
- The main menu's Load panel (`URafMainMenuWidget`, `URafWorldEntryWidget` in `Source/Raf/Online`) lists the saved worlds.

## How it works

### Who runs what

| Where | What happens |
|---|---|
| Server | Loads the world when the map starts, restores it before anyone spawns, places each player from their record as they join, and saves: on the autosave timer, when a player leaves, and when the world closes. |
| Clients | Nothing new. The restored state reaches them through the replicated properties that already carry it, late joiners included. They never read or write world files. |

Nothing new replicates.

### Which world, and where it's saved

- **Host** starts a new world (the user's call, 2026-11-08), kept alongside the others: it opens Game Map, the generated world `Lvl_WorldGenTest`, with `?World=World_<n>`. The number follows the highest world saved (`MakeNewWorldId`), and the world's name is `World <n>`.
- **Load** opens a panel listing the saved worlds (the user's call, 2026-11-08), most recently played first, with each one's map, time played and when it was last played (`ListWorlds`). Picking one hosts it on its own map (`URafSessionSubsystem::HostWorld`).
- **PIE playing a map directly** continues that map's own world by default (the user's call, 2026-11-08): `PIE_Lvl_ThirdPerson` in `Lvl_ThirdPerson`, `PIE_Lvl_WorldGenTest` in `Lvl_WorldGenTest`. Stop and play again, and you're where you left off.
  - These worlds are marked as PIE's own (`bPIEWorld`), and the Load panel doesn't list them.
  - Editor Preferences > General > Raf Save > **Save In PIE** turns this off, per user, for fresh plays while tuning a level. **PIE World** names the worlds.
  - PIE through the main menu (play `Lvl_MainMenu`) uses Host and Load like the game.
- Each world is one file, `Saved/SaveGames/Worlds/<world>/World.sav`, in the engine's save game format (`UGameplayStatics::SaveGameToMemory`), uncompressed. Shipping builds keep `Saved` in `%LOCALAPPDATA%\Raf`; the editor and Development builds keep it in the project or next to the game. Worlds get their own folder because the engine's slot list (`GetSaveGameNames`) returns every `.sav` in `SaveGames`, including the Enhanced Input settings slot.
- **Writes can't leave a half-written save.** A save goes to `World.sav.tmp` first, which then replaces `World.sav`, and the file it replaces becomes `World.bak`. When `World.sav` can't be read, the backup is loaded instead.
- **A save that can't be used is never written over.** When it can't be read, comes from a newer build, or belongs to another map, the session starts fresh, saves nothing, and logs why.

### What's saved

| Thing | Saved | Found again by |
|---|---|---|
| Actors with a Raf Save | transform, and the root's velocities when it simulates physics; the SaveGame fields of the actor and its components | placed in the level: name. Spawned during play: an ID, and the actor is spawned again from its class |
| Actors attached to those, without a Raf Save of their own (vehicle attachments), pawns too, unless a player controls them at the time | SaveGame fields of the actor and its components | `<mount>` and `<mount>.<component>`, like part IDs: `LeftEngine.Thruster` |
| Placed actors with a Raf Save that were destroyed (picked-up drops) | their names | destroyed again on load |
| Players | position, view direction, the SaveGame fields of the pawn, its components (Inventory and Hotbar) and its attachments | player key, see "Players" |
| The world generator's terrain | its seed: the terrain is built from the seed alone | `ARafWorldGenerator::ChooseSeed` takes the saved seed before any other |
| Megastructures (`Source/Raf/World`) | not as actors, since the generator spawns them where the plan puts them: each one's state as an actor record keeps it apart from its transform (its own SaveGame fields, its components' and its attached actors'), kept by the generator in its own SaveGame field, brought up to date before every save, and every one the world spawned comes back when it loads | the megastructure's region in the plan, then each object by key, as in a record |

The SaveGame fields so far:

| Field | On |
|---|---|
| `Slots` | `URafInventoryComponent` (with `FRafItemStack`'s `Item` and `Count`) |
| `Item` | `ARafItemDrop` |
| `bIsOn`, `Health` | `URafVehiclePartComponent` |
| `ThrustFraction` | `URafThrusterComponent` |
| `Links` | `URafVehiclePartsComponent` (with `FRafVehicleLink`'s fields) |
| `bInteractionEnabled` | `URafInteractableComponent` |
| `bIsOn` | `URafToggleInteractableComponent` (the test vehicle's and greybox room's doors) |
| `MegastructureStates` | `ARafWorldGenerator` (with `FRafMegastructureState`'s `Region`, `Fields` and `Objects`, and `FRafSavedObject`'s `Key` and `Data`) |

Not saved: settings (saved per PC already, see `Source/Raf/Settings`), UI state, the open container, sessions, and the test motion component's drift.

### How fields are written

- **The `SaveGame` flag** marks a field to save: `UPROPERTY(SaveGame)` in C++, or the SaveGame checkbox in a Blueprint variable's advanced details. Members of a saved struct need it too.
- `URafWorldSaveGame::WriteFields` writes only those fields, each tagged with its name, through `FObjectAndNameAsStringProxyArchive` with `ArIsSaveGame`. So adding or removing a field keeps old saves working: a missing field keeps its default, and an unknown one is skipped.
- **Values equal to the defaults are written too** (`ArNoDelta`), so changing a default later never changes a saved value.
- **Only reflected fields are written**, through `SerializeScriptProperties`, never a class's own `Serialize` code, which can differ between editor and packaged builds.
- **Each blob records the engine versions it was written with**, and only the custom versions it used, so a later engine reads it the same way.
- **References to assets become paths.** On load they follow redirectors and `[CoreRedirects]`. References to actors or components don't survive a save; keep IDs instead.

### Loading

The engine spawns the host's pawn before `BeginPlay`, so the order is:
1. `ARafGameMode::InitGame` reads the `World` option (or the PIE world) and `BeginWorld` loads the file, or starts a new world.
2. Players are held: `PlayerCanRestart` says no until the world is restored.
3. `StartPlay` lets everything begin play, which sets the defaults (starting items, full health). Then `ApplyWorld`:
   - destroys the listed placed actors
   - restores the placed actors' records
   - spawns the spawned actors again: deferred, with the actor's own fields set before it finishes spawning, as Expose on Spawn values are
   - restores transforms (a teleport), velocities and fields, then calls `IRafSaveable::OnRafLoaded` on what it restored, and broadcasts the Raf Save's `OnLoaded`. Each saved object goes to the first object with its key, as only the first was saved, and a saved key that finds nothing is logged and dropped at the next save.
   - restores the world generator's record with the rest of the placed actors, megastructures' states included, and the generator's `OnRafLoaded` spawns every megastructure the world had spawned, so they stand before the spawned actors players left in them are restored. Each gets its state right after it begins play, then `OnRafLoaded` on what was restored, the same order as here (`ReadActorState`). Last, the Raf Save of each attached actor restored broadcasts `OnLoaded`: those have no records, so this is their restore.
4. The waiting players start: `RestartPlayer` spawns a returning player at their saved place, or relative to their vehicle's current transform when they were aboard, and `ApplyPlayer` restores their inventories and view. Standing on the deck, they ride the vehicle as usual. One saved mid-jump comes back in the air, so `ApplyPlayer` bases them on the vehicle when its floor is below them, and they land on their spot even while it moves. One restored in water swims, and is neither based nor held. A player with no record starts at a Player Start with starting items, as before.

**Waiting for ground.** In a level with a world generator, the terrain is built after play starts, and its collision cooks a little later still. So restored players' characters, and physics bodies with gravity such as drops, are held still until there's ground under them:
- a WorldStatic or WorldDynamic hit within **Ground Check Distance** (Project Settings > Game > Raf Save, 50 m) below them, which also counts vehicle decks
- a character's movement is off while it waits, and a body's simulation is off; the body gets its velocities back when it's let go
- after **Ground Wait Timeout** (15 s) they're let go anyway, with a warning, for example when the saved spot was over a deep cave
- players restored aboard a vehicle or in water, and bodies without gravity, such as the floating test vehicle, never wait

The server holds a client's character, and the client's own movement follows through the server's corrections. A client's own terrain can finish a moment later than the server's, so a client may stutter briefly after it's let go.

**Late actors.** A placed actor that isn't in the level when the world is restored keeps its record, and is restored when it registers (a World Partition cell loading later). Records that never find their actor, such as one renamed or deleted in the editor, or a spawned actor whose class is gone, are kept rather than lost, with a warning at load.

**After a load, objects run what they run on a late join.** C++ RepNotifies don't run on the server, so `OnRafLoaded` broadcasts the change events that the RepNotifies broadcast on clients: a part's `OnSwitched` and `OnHealthChanged`, a thruster's `OnThrustChanged`, the toggle's `OnToggled` (the test vehicle's door moves), an inventory's `OnInventoryChanged`. An inventory also fits its saved stacks to its current `SlotCount` and max stacks, adding what doesn't fit to that inventory's other slots, as `AddItem` would, and logging what's lost.

### Saving

- **When:** every `AutosaveInterval` (on the game mode, 300 s), when a player leaves, and when the world begins tearing down (`FWorldDelegates::OnWorldBeginTearDown`), which covers Leave Session, Quit Game, closing the window and stopping PIE. A crash loses at most the time since the last save. `raf.Save.Now` saves at once.
- The world is gathered and serialized on the game thread in one frame, so a save is one moment of the game. Only the file write runs in the background, one write after another; the closing save waits for its write.
- Right before gathering, `URafSaveSubsystem::OnGatheringWorld` lets an object that keeps other objects' state in its own SaveGame fields bring it up to date; the world generator writes each megastructure's there. `WriteActorState` and `ReadActorState` write and restore an actor's state as a record does, apart from its transform, for objects like these, attached actors with a Raf Save of their own included. Such an actor is registered with `RegisterSavedByOther`, and the save then keeps no record of it or of anything attached to it.
- Nothing saves before the world is restored, since that would replace the loaded world with the level's defaults.

### Players

- **Records live in the host's world** (the user's call, 2026-11-08), as in most co-op games: inventories are server-owned already. A record stays while its player is away.
- **The player key** is the platform ID, `<subsystem>:<id>` (`STEAM:7656…` on Steam).
  - PIE and the Null subsystem give players a new ID every run, and `OSSNull.ForceStableNullId` gives every PIE window the same one.
  - So in development builds, `URafLocalPlayer` sends a test key at login, which the server prefers: `-RafPlayerKey=<key>` from the command line, or else `PIE-<window>` in PIE (window 0 is the listen server's). Shipping builds ignore it, since a client could claim another player's key.
  - Until Steam auth is on (see `Source/Raf/Online`), the server trusts the Steam ID a client claims, so a friend could load another friend's character. Fine for friends-only co-op.
- **When a record is stored:** in `ARafPlayerController::Destroyed`, before the pawn is let go, and at every save for everyone playing.
  - A client that leaves gets its pawn destroyed before `GameMode::Logout` runs.
  - The host's own player is sometimes removed before the world closes: when Stop ends PIE with only the host's window open, when Quit Game in the host's window ends PIE, and when the host closes the window of a Standalone or packaged game (the engine removes a closed window's player on the next tick, then exits). Its controller is destroyed, which unpossesses the pawn and runs `Logout`, all before the closing save, so a record taken only at that save would miss the host. When Stop ends PIE with a client's window open too, or Quit Game ends a Standalone or packaged game, the world begins tearing down first instead, and the closing save stores the host's record with everyone else's.
  - A player who leaves before their record was restored onto a pawn keeps the old one.
  - A player in `raf.Debug.Noclip` has no pawn, so their record comes from the character they left (`ARafPlayerController::GetNoclipCharacter`): where it waits, and its inventories.
- **Aboard a vehicle**, meaning riding it (`URafVehiclePassengerComponent::GetVehicle`, see "Riding" in `Source/Raf/Vehicles/README.md`), the place and view are also stored relative to it (`FRafSavedPlayer::Vehicle`), so a player who returns after the vehicle flew on comes back on its deck. Characters spawn upright, with the saved yaw.
- If the saved spot is blocked, the player starts at a Player Start, and still gets their inventories back.
- The record is restored once per visit, so a respawn doesn't restore it again.

### Versions and names

- `ERafSaveVersion` is the save format's version. A save from a newer build is refused, with a message. Older ones would be upgraded in `BeginWorld` once there are any.
- **Saves refer to things by name, like assets do** (AGENTS.md's "Reflected names are an API"):
  - the item assets in inventories and drops, by path
  - the classes of spawned actors, by path
  - SaveGame field names
  - component names and mounts, megastructures' components included
  - placed actors' names in the level

  Renaming or moving any of them drops that state from existing saves, unless a `[CoreRedirects]` entry covers it (assets, classes, fields). Component and actor names have no redirects.
- **Megastructures' state follows their region.** A change to the megastructure plan, such as another Megastructure Spacing or cave cell size, gives regions other rooms, and a saved state then goes to whatever room its region holds, or to none.

## Making content

- **Save an actor:** add a **Raf Save** component (Components panel, or `CreateDefaultSubobject` in C++). Its transform is saved unless **Save Transform** is off, and so are the SaveGame fields of the actor, its components and its attachments.
- **Save a field:** tick SaveGame in a Blueprint variable's advanced details, or add `SaveGame` to a C++ `UPROPERTY`. Mark replicated state, not derived or cosmetic state.
- **React to a load:** bind the Raf Save's **On Loaded** in the actor's graph, or implement `IRafSaveable` (`OnRafLoaded`) on the actor or component. Do there what the RepNotify does on clients. Both also run for an actor attached to a megastructure, when the megastructure's state comes back.
- **Don't put a Raf Save on a player's pawn:** a player's pawn is saved with its player, and a Raf Save on a player-controlled pawn is ignored.
- **Attaching a character,** as a seat or helm might: the save leaves out pawns only while a player controls them. A player's character that nobody possesses at a save would then be saved with what it's attached to, as well as with its player: one left behind in `raf.Debug.Noclip`, or the host's at the closing save. Nothing attaches characters yet. The first thing that does should widen `IsPlayerPawn` in `RafSaveSubsystem.cpp` to cover them.
- **Spawned actors** are saved when they have a Raf Save and are spawned on the server. Give each attachment its own mount, since two attachments on one component share a key and only the first is kept.

## Testing

PIE continues each map's own world without any setup. To start a PIE world over, stop PIE and run `raf.Save.DeletePIEWorld` in the editor's console (it deletes `Saved/SaveGames/Worlds/PIE_<map>` for the open map, or the map named after it). To play fresh for a while, untick Editor Preferences > General > Raf Save > **Save In PIE**.

Debug tools, in the host's window (instance 0 with `raf.Debug.ExecOn`):
- `raf.Save.Debug 1` shows the world, its file, the last save and the player records, and labels every saved actor with its save ID.
- `raf.Save.Info` logs the saved actors (ID, position, speed, saved objects), destroyed placed actors and player records to `LogRaf`.
- `raf.Save.Now` saves at once.

Every load and save logs a `LogRaf` line starting with `Save:`.

In PIE with Net Mode "Play As Listen Server", 2 players, in `Lvl_ThirdPerson`:
1. **First run:** the log says `starting new world 'PIE_Lvl_ThirdPerson'`. In the host's window, `raf.Inventory.Give DA_Rope 15 1`. The client drops some rope on the ground and walks aboard `BP_TestVehicle`. The host starts the left engine, closes the door, and stays on the ground.
2. **Stop PIE.** The log says `saved world 'PIE_Lvl_ThirdPerson' (closing)`.
3. **Play again.** On both screens:
   - the vehicle is where it was, still moving with the engine on, and the door is closed
   - the rope lies where it fell
   - the client is aboard at its spot, facing the same way, with its rope
   - the host stands where it stood

   The log shows `loaded world`, `restored world` and `restored player` lines.
4. **Rejoin aboard a moving vehicle:** the client uses Leave Session, waits while the vehicle moves on, then reconnects with `open 127.0.0.1:17777` from its menu. It comes back on the deck where it stood, with its rope.
5. **Picked-up placed drops:** place a Raf Item Drop in the level, pick it up, stop and play again. It stays gone.

**Generated terrain**, the same pass in `Lvl_WorldGenTest`:
1. Play, note the log's `world seed N`, and swim out of the vehicle down to the terrain. Drop something there; it sinks to the ground.
2. Stop and play again. The log says `world seed N (saved world)` with the same N, and the terrain is the same.
3. The drop waits on the ground (`waits for the terrain under it`), then `has its ground after ... s`, and doesn't fall through. The host swims where it was, without waiting.

**Through the main menu**, in PIE with `Lvl_MainMenu` as the map, or Standalone with `-nosteam`:
1. Host, play for a bit, then Quit Game.
2. Play again and press Load. The panel lists `World 1` with its map, time played and when it was last played. PIE's own worlds aren't in the list. Pick it, and the world continues.
3. Back, then Host: a new `World 2` starts, and Load lists both, newest first. Esc and Back close the panel.

Without Save In PIE, playing a map directly starts fresh and saves nothing, and the log says why.

## Not done yet

The user chose the designs below on 2026-11-08.
- **More in the Load panel:** deleting and renaming worlds, and naming a new world or giving it a seed. There's no Save button: autosaving plus saving on leave and quit is enough for now.
- **The procedural world:**
  - **Settings.** A world should keep the terrain settings it was created with, so retuning the generator shows only in new worlds. Only the seed is saved so far. Clients build terrain from their own copy of the settings, so the saved settings would have to replicate too.
  - **A generator version** that warns when code has changed the terrain's shape. `FRafWorldRecipe` (`Source/Raf/World`) now holds what a world's terrain is generated from, `GeneratorVersion` included, so saving it would cover both this and the settings above. Chunk builds still take their layout from the generator's grid, so a loaded recipe would have to set the grid too.
  - **Holding new players** until the ground exists, not only restored ones (the World README's "Holding players until the ground exists"). Only players in air need it.
  - **Drops nobody is near** are stored with their chunk when it unloads, and come back when it loads.
  - **Chunk patches** cover generated objects only, since the terrain stays static: what players took or changed, under IDs the generator hands out per chunk. Megastructures are the first: the generator keeps their state under their region (see What's saved).
- **Seamless travel** keeps no records yet (`InitSeamlessTravelPlayer`).
- **Steam Cloud** (Steamworks Auto-Cloud on the `Worlds` folder), save thumbnails, compression, and region files for big worlds.
- **Attachments mounted during play** need their class and mount in the record.
- **Drops aboard vehicles** (deferred, see `Source/Raf/Inventory`).
