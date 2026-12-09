---
name: raf-headless
description: Checking Raf's runtime behaviour and reading its assets without an editor window or PIE - a temporary probe command run headless with -ExecCmds, a headless listen server and client pair for replication and prediction, a Python commandlet that reads assets, and headless runs while an editor is open. Use when a change needs a runtime check or an asset read you can run yourself.
---

# Headless runs in Raf

The game runs headless from the editor binary and quits when its commands are done. `Source/Raf/World/Generation.md`'s "Without opening the editor" has the command line, and your `DevMachines/` file the paths.

## Running

- **Build `RafEditor` in your own worktree** and run against that worktree's `Raf.uproject`. Nothing touches an open editor's binaries, given your machine file's build flags.
- **Keep the run's files out of the project:** `-UserDir=<scratchpad>/userdir/` and `-abslog=<scratchpad>/run.log`. Terrain hashes land in `<userdir>/Saved/WorldHashes`.
- **Wrap the command in a watchdog** whose output goes to `/dev/null`: a piped `sleep` keeps the shell waiting.
- **A seed and a place:** `-DPCVars=raf.World.Seed=N` with a fresh `?World=` name gives the run that seed. `BugItGo X Y Z 0 0 0` then moves the character there in ghost mode, so `raf.World.Megastructures` lists the rooms around any point.
- **The runs load Unreal MCP's plugin but never start its server,** so they don't take port 8000 from an open editor and need no editor lock. They aren't editors: don't count them when checking whether the editor is open.

## A probe command

- **Write a temporary `.cpp`** with an `FAutoConsoleCommandWithWorldAndArgs`. Keep the master copy in the scratchpad, copy it into the system's folder only for the build, and delete it before committing. Rebuild without it afterwards.
- **Schedule its steps** on `World->GetTimerManager()`, waiting about 4 s for the player to spawn. Log to `LogRaf` with a `[probe]` tag and end with `GEngine->Exec(World, TEXT("quit"))`.
- **Steps can** teleport characters, kick a vehicle's hull (`SetPhysicsLinearVelocity`), or run other console commands (`raf.World.GoToMegastructure 0` works in Standalone).
- **Run it** with any map and `-ExecCmds="<command>"`.
- **One process is the host,** so this checks rules and geometry, not replication.

## A listen server and a client

Two processes test replication and prediction.

- **Start** a headless listen server (map `/Game/ThirdPerson/Lvl_ThirdPerson?listen`) and, about 15 s later, a client (`127.0.0.1` in place of the map), each with its own `-UserDir` and `-abslog`, plus `-nosteam`.
- **Cap the frame rate:** `t.MaxFPS 60` in both `-ExecCmds`. An uncapped headless client runs at thousands of frames a second, and on a moving base it overflows the 96 saved moves ("CreateSavedMove: Hit limit"), which wrecks prediction.
- **Drive the probe from an `FTSTicker`** that finds the game world each frame, since the client's world changes when it connects. Branch on `GetNetMode()`.
- **Lag and corrections:** `-PktLag=75` on both gives about a 150 ms round trip. `p.NetShowCorrections 1` logs every correction with the move time, and `-LogCmds="LogNetPlayerMovement Log"` shows the engine's dropped corrections.
- **A vehicle:** the server can spawn the C++ `ARafTestVehicle` at scale 1 high above the level and `TeleportTo` both players into it; the teleports themselves draw corrections.
- **`Lvl_ThirdPerson`'s placed `BP_TestVehicle`** is at 0.6 scale and yawed 180°, and logs four `link … which the vehicle doesn't have` warnings at start. `Lvl_WorldGenTest`'s is at scale 1. Scale probe offsets in local space before `TransformPosition`, which applies the scale again.

## Reading assets

- **A Python commandlet** reads assets with no editor open: your worktree's `Raf.uproject` with `-run=pythonscript -Script=<scratchpad>/read.py -unattended -nullrhi -nosplash -nosound`, plus the `-UserDir`, `-abslog` and watchdog above. It takes about 20 s, and `print` lines land in the log as `LogPython`.
- **In the script,** `unreal.load_asset('/Game/Input/Actions/IA_Move')` loads an asset, and `unreal.get_default_object(unreal.EditorAssetLibrary.load_blueprint_class('/Game/Vehicles/BP_TestVehicle'))` gives a Blueprint's class defaults. Read either with `get_editor_property('<snake_case name>')`.
- **Don't save from it:** assets change only through Unreal MCP (AGENTS.md).
