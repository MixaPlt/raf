# AGENTS.md

## Project

Raf is a co-op game about underwater research: players crew a physics-driven submarine and walk around inside it while it moves. It's an Unreal Engine 5.8 C++ project (one runtime module, `Raf`) from the Third Person template; the user works in Rider.

## Working rules

- **Plan first.** Before adding a class or touching more than one header/source pair, list the files, the behavior that must stay the same, and how you'll verify it. Change only what the task needs: no drive-by renames, reformatting or refactors, and no features, debug tooling or polish the task didn't ask for.
- **Keep it simple.** Take the simplest solution that works, and don't overthink. Write comments, docs, commit messages and replies laconically: short sentences, only what the reader needs, no notes about edge cases of behavior that works.
- **Design is the user's call.** Ask about anything players would notice that the task leaves open (feel, tuning, controls, what a feature does); choose implementation details yourself and say what you chose. Decisions recorded as the user's call in rules files and READMEs stand until the user changes them. Check the user's suggestions too: say what one costs or breaks before applying it.
- **Tunables are properties:** `EditAnywhere` `UPROPERTY`s with `Units` and `ClampMin`, not literals.
- **Reflected names are an API:** assets refer by name to `UCLASS`, `USTRUCT`, `UENUM`, `UPROPERTY`, `UFUNCTION`, default subobject and `BindWidget` names, and to Blueprint members; so do saves (see Save). Rename or remove one only when asked, then add a `[CoreRedirects]` entry where one applies and list the assets to re-save.
- **New C++ defaults don't reach overrides:** Blueprints, placed actors and saved worlds keep their values. Name the ones to check.
- **Hands off** engine files and the generated `Binaries/`, `Intermediate/`, `Saved/` and `DerivedDataCache/`; reading them is fine. Assets change only through Unreal MCP.
- **Three repos.** This one is public and holds the code. `Content/` and `SourceArt/` are private submodules (`raf-content`, `raf-sourceart`) in Git LFS, without branches or PRs: commit assets inside the submodule, push to its `master`, then move the pointer in your code PR (`git update-index --cacheinfo 160000,<commit>,Content` works where the submodule isn't checked out). Never add assets to this repo: `.githooks/pre-push` refuses them.
- **Docs change with the code:** the system's README and rules file (its `paths` included) in the same change; this file only for a new system or a general rule. Rules for a tool few sessions use go in that tool's skill.
- **Worktrees.** Each session works in its own git worktree under `.claude/worktrees/`. The main checkout is the user's, so never switch branches or reset there. An editor is bound to the checkout it was built and launched from: Unreal MCP, PIE and everything it saves act on that folder, so your worktree's editor changes only your worktree, where its `Content/` changes are committed. If `Content/` and `SourceArt/` are empty, run `Scripts/worktree-assets.sh`. Never use a bare `git stash` (every worktree shares one stash list), and commit only your own changes.
- **One PR at a time.** When work splits into PRs that build on each other, open the next only after the one before it has merged, on a branch from master: stacked PRs need a rebase after every squash merge.

## Code layout

- **One folder per system,** `Source/Raf/<System>/`, with a `README.md` (files, how it works, making content, testing, not done yet), a rules file `.claude/rules/<System>.md` whose `paths` cover the folder and the files elsewhere it depends on or that use it, and a line under Systems. `Vehicles` and `Interaction` are the models.
- **Flat includes** (`#include "RafVehicle.h"`): add every new folder to `PublicIncludePaths` in `Raf.Build.cs`.
- **Naming:** `Raf` after the engine prefix (`ARafVehicle`, `IRafInteractable`), and file names without the prefix (`RafVehicle.h`). Console variables and commands are `raf.<System>.<Name>`; tools for several systems go in `raf.Debug`.
- **Features are components** (`URafVehiclePassengerComponent`, `URafInteractorComponent`), not more code in `ARafCharacter`.
- **Comments:** a `/** */` on every `UPROPERTY` and `UFUNCTION` (the editor's tooltip); inline comments say why. Don't rework existing comments in passing: tell the user about a wrong one.
- **Logging** goes to `LogRaf` (`Raf.h`): log rejected and unexpected cases. Lines every machine writes start with `RafMachineTag` (`[host]` or `[client]`). A new system gets a `raf.<System>.Debug` variable for debug drawing. List every console variable and command in `Source/Raf/ConsoleCommands.md`.
- **Input:** `ARafCharacter` binds Enhanced Input actions to public `Do*` functions (`DoMove`, `DoInteract`…), so touch UI can call them too. An action that must work without the pawn's input, like `DoGameMenu`, binds on `ARafPlayerController`.

## Multiplayer

Every gameplay feature works for a listen server and its clients. Before writing one, state what runs on the server, on the owning client and on every machine, what replicates, and how a late joiner gets the state.
- **State lives in replicated properties,** not multicast RPCs, which late joiners and clients outside relevancy miss. Multicasts are for one-off cosmetics.
- **Effects read state at BeginPlay, then follow events:** no RepNotify comes for a value a client already has, such as a default, and the host gets no event for the starting value.
- **The host is a player too:** C++ RepNotifies don't run on the server, so the server runs the same reaction when it changes a value (`URafToggleInteractableComponent::SetIsOn`).
- **Clients send intent; the server decides.** Server RPCs go through what the client owns (its pawn, controller or player state), from components that replicate, and the server re-checks reach, `CanInteract` and ownership (`URafInteractorComponent::InteractWith`).
- **Right check:** `HasAuthority()` for gameplay state, `IsLocallyControlled()` or `IsLocalPlayerController()` for input, HUD, camera and cosmetics. The host passes both.
- **Forces on replicated physics bodies** follow from replicated state and run on every machine, as part thrust does; a force only the server applies reaches clients late, through correction.
- **Vehicles move under everything:** keep lasting positions relative to the vehicle, attach or base what's spawned or dropped aboard, and give server checks slack (`ServerDistanceTolerance`).

## Systems

Each system has a README (`Source/Raf/<Folder>/README.md`) and a rules file (`.claude/rules/<Folder>.md`) with its essentials and the user's calls. Claude Code loads a rules file only when you open that system's files, not on searches, Unreal MCP calls or a subagent's reads, so read the rules file of every system your change touches before planning, assets included.

- **Vehicles:** vehicles and riding them. For anything aboard a vehicle, removing what characters stand on, and new pawns.
- **VehicleParts:** engines and thrusters in mounted attachments. For vehicle devices, controls and part damage.
- **Interaction:** interactables and the Interaction trace. For anything players use, and collision presets.
- **Inventory:** slot inventories, items and drops. For items and containers.
- **UI:** the HUD, inventory screen and in-game menu. For screens and widgets.
- **Online:** hosting and joining over Steam, and the main menu. For sessions, travel and Steam tests.
- **Settings:** the settings screen and rebindable input. For input actions and player settings.
- **World:** the endless generated terrain, caves, where outposts stand, and biomes, with depth zones and terrain surfaces. For levels, terrain, anything generated from the seed, and anything that depends on depth or biome.
- **Outposts:** outposts built from modules on a grid, with doors, panels and adapters in their openings. For modules, inserts, layouts and their saved state.
- **Save:** the host's world save. For state that should survive a reload, and renames.
- **Water:** air volumes, where water is, and swimming in it. For anything in water or in air, flooding, and character movement in water.
- **Climbing:** ladders and climbing them. For ladders, custom movement modes, and movement state that client and server must predict together.
- **Grabbing:** physics props players hold, let go of and throw. For loose objects, carrying things by hand, and the Attack inputs.
- **Creatures:** creatures, their AI and procedural animation, and the navmesh. For enemies, anything alive, AI navigation and skeletal meshes.

## Building and testing

- **Your machine:** before building, checking for the editor or reading the log, read your OS's file in `DevMachines/` (only that one), and update it when the machine's setup changes.
- **Engine source** is in the installed engine's `Engine/Source`. Read it to confirm APIs: 5.8 deprecated several.
- **Headless first:** check what you can in a headless run on your worktree's own build (the `raf-headless` skill): runtime and replication probes, terrain hashes, asset reads. Launch an editor only for what needs one: asset edits, checks that need rendering, and the user's PIE tests.
- **Your editor:** launch your worktree's editor only while no other checkout's editor is open; if one is, ask the user. Drive (Unreal MCP, PIE) only the editor you launched, and close it when your work is done. An editor you didn't launch isn't yours: leave it alone. Your machine file has the launch and close commands.
- **Which build:** check whether your checkout's editor is open.
  - Closed: build `RafEditor`. Never while it runs: it can't take new classes or layout changes, and the build may hot-reload into it.
  - Open, with Live Coding available, Unreal MCP connected to it and no reflected-member or class-layout change: Live Coding (`CompileLiveCoding`).
  - Open otherwise: the compile check, building `Raf` (Game), which leaves the editor's binaries alone. It skips `WITH_EDITOR` code (say so), and only the editor build catches a module missing from `Raf.Build.cs`. The change reaches the editor and PIE only through the editor build, so ask the user to close the editor; Blueprint edits that depend on it wait for the restart.
- **Done** means the build that Which build picks passes, the docs are updated, and a gameplay change ends with a test plan: Play As Listen Server with 2 or more players, a fresh or saved world (see Save), the steps, and what the host and a client should each see, plus a pass aboard a moving vehicle where it applies (see Vehicles). There are no automated tests or linter; the user verifies in PIE. After they test, read `LogRaf` (through Unreal MCP or the editor log) before asking what they saw.
- **Esc** opens the in-game menu in PIE; Stop is Shift+Esc on every machine.

## Assets and Unreal MCP

- **Names and places:** the usual prefixes (`BP_`, `WBP_`, `IA_`, `M_`, `SM_`) in `Content/<System>/`; a model's meshes and materials go in a folder named after it beside its Blueprint (`Content/Vehicles/ResearchSub/`), and input actions in `Content/Input/Actions/`.
- **No content paths in C++:** C++ bases are `UCLASS(abstract)`, and Blueprint subclasses set the assets (the rules files name the few exceptions).
- **Levels:** the game starts on `/Game/Online/Lvl_MainMenu`; Host opens Game Map, `/Game/World/Lvl_WorldGenTest` (the user's call), where the editor starts too. The global game mode is `BP_GameMode`, in `Content/Core/` with `BP_Character`, `BP_PlayerController` and `BP_SpectatorPawn`.
- **Unreal MCP** (`unreal-mcp`) works while an editor is open: its server starts with it. Call its tools only on your own editor (see Your editor). If it isn't connected, say so and give the user editor steps; don't ask them to open the editor for questions the code answers. How to call its tools: `.claude/skills/raf-unreal-mcp/SKILL.md`.
  - Reading is free: inspect assets, properties and logs instead of asking. Without your own editor, read assets headless.
  - Before editing assets or a level, list the changes and ask the user to save: edits aren't always undoable. Stop on any result that isn't an explicit success. Save what you changed, and list it for the user to commit.
  - Check `IsPIERunning` before editing, and say before starting or stopping PIE: it takes over the user's viewport.
  - Don't delete or move assets unless asked.
