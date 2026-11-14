# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project

Raf is a co-op multiplayer game about underwater research: players crew a submarine, a physics-driven craft they walk around inside while it moves. Biomes can change vertically, with depth, as well as across the world. It's an Unreal Engine 5.8 C++ project (one runtime module, `Raf`) started from the Third Person template. The user works in Rider.

What that means for code:
- Every gameplay feature has to work for a listen server and its clients.
- Players spend most of their time standing on moving physics bodies.
- A place's biome depends on its depth too, so code that asks which biome a point is in passes the full position, not only X and Y.

## Working rules

- **State the plan first.** Before a change that adds a class or touches more than one header/source pair, list the files you'll change, the behavior that must stay the same, and how it will be verified. Change only what the task needs: no drive-by renames, reformatting or refactors.
- **Design is the user's call.** When a request leaves open something players would notice (feel, tuning, controls, what a feature does), ask. Choose implementation details yourself and say what you chose. Decisions recorded in this file and the system READMEs stand until the user changes them.
- **Tunables are properties.** Gameplay numbers (distances, speeds, forces, timings) go in `EditAnywhere` `UPROPERTY`s with `Units` and `ClampMin` meta, not literals, so the user can tune them in the editor.
- **Reflected names are an API.** Saved assets refer to C++ by name: `UCLASS`, `USTRUCT`, `UENUM`, `UPROPERTY` and `UFUNCTION` names, default subobject names (from `CreateDefaultSubobject`), and widget names bound with `BindWidget` or `BindWidgetOptional`. Blueprint variables, functions and events are referenced by name the same way. Without Unreal MCP, Claude can't see those references. Don't rename or remove one unless the task asks for it. When you do, add a `[CoreRedirects]` entry to `Config/DefaultEngine.ini` where one applies, and list the assets the user should open and re-save.
- **New C++ defaults don't reach overrides.** Blueprints and placed actors that already override a property keep their value. Name the ones the user should check.
- **Hands off** engine files (read them, never edit), `.uasset` and `.umap` files on disk (change assets only through Unreal MCP), and the generated `Binaries/`, `Intermediate/`, `Saved/` and `DerivedDataCache/` folders. Reading `Saved/Logs` is fine.
- **Docs change with the code.** A change to how a system works updates its README in the same change, and this file too when a cross-file essential changes.

## Building and verification

- **Engine:** an installed UE 5.8 build at `D:\Programs\IDEs\Unreal\UE_5.8` on this machine. Its source is under `Engine\Source`. Read it to confirm APIs, since 5.8 deprecated several (for example, the `UPrimitiveComponent` movement-base functions now use `FMovementBaseInterfaceData`).
- **Editor build.** The editor must be closed: Live Coding blocks this build, and it can't handle new UCLASSes or class layout changes anyway. Run from PowerShell:
  `& "D:\Programs\IDEs\Unreal\UE_5.8\Engine\Build\BatchFiles\Build.bat" RafEditor Win64 Development "-Project=D:\Projects\UnrealEngine5\Raf\Raf.uproject" -WaitMutex`
- **Compile check while the editor is open.** Build the Game target instead: the same command with `Raf` in place of `RafEditor`. It takes about a minute and doesn't touch the editor's DLL. It skips `WITH_EDITOR` code, so say when editor-only code went unchecked. It also links everything into one executable, so a module missing from `Raf.Build.cs`'s dependencies only shows up in the editor build, which links each module on its own (a missing `SlateCore` got past it that way).
- **Build every C++ change.** Before calling C++ work done, run the editor build if the editor is closed (`Get-Process UnrealEditor -ErrorAction SilentlyContinue` returns nothing), or the compile check if it's open. Fix errors and report the result. When the change adds or alters reflected members or class layouts, tell the user to close the editor and rebuild rather than use Live Coding.
- **Testing:** there are no automated tests and no linter. The user verifies gameplay in PIE. End every gameplay change with a test plan: Net Mode "Play As Listen Server" with 2 or more players, the steps, and what the host and a client should each see. Add a pass aboard a moving `BP_GreyboxVehicle` when the feature can be used there. Esc opens the in-game menu, but in the editor it's PIE's Stop shortcut, which the editor checks before the game sees a key. So each user rebinds Stop to Shift+Esc in Editor Preferences > General > Keyboard Shortcuts > Play World (a per-user setting; a project `[ProjectDefinedChords]` entry in `DefaultEditorSettings.ini` had no effect in 5.8).
- **Results as text.** Log rejected and unexpected cases to `LogRaf`. New systems get a `raf.<System>.Debug` console variable for debug drawing, like `raf.Interaction.Debug`. `Source/Raf/ConsoleCommands.md` lists every console variable and command; a new or changed one updates it in the same change. After the user tests, read the log before asking what they saw: `GetLogEntries` with category `LogRaf` through Unreal MCP, or `Saved/Logs/Raf.log`.
- **Solution files** (`*.sln`, `*.slnx`) are generated and ignored by git.

## Assets and content

- `.uasset` and `.umap` files are binary. Claude edits Blueprints, widgets, levels and properties only through Unreal MCP (below). When it isn't connected, write the C++ and give the user editor steps.
- **Asset names and places.** New assets get the usual prefixes (`BP_`, `WBP_`, `IA_`, `M_`, `SM_`) and go in `Content/<System>/`, except input actions, which go in `Content/Input/Actions/`.
- The template keeps content references out of C++. C++ base classes are `UCLASS(abstract)`, and their Blueprint subclasses set the assets (for example, `BP_ThirdPersonCharacter` sets the mesh and anim BP for `ARafCharacter`). The one exception is `ARafGreyboxVehicle`, which loads `/Engine/BasicShapes/Cube`.
- Levels store one file per actor under `Content/__ExternalActors__/<Map>/`, so editing a level adds or changes files there.
- **Git LFS.** Binary files are stored with Git LFS; text stays in plain Git. `.gitattributes` lists the binary types: Unreal packages, plus source art, audio, video, fonts and archives in either letter case. A new binary type needs a line there, then `git add --renormalize .` to move files of that type that are already committed.
- The game starts on the main menu, `/Game/Online/Lvl_MainMenu` (Game Default Map), whose World Settings override the game mode with `BP_MainMenuGameMode`. Host opens Game Map (Project Settings > Game > Raf Online), the generated world `/Game/World/Lvl_WorldGenTest` (the user's call), and the editor starts on that level too. The global game mode is `BP_ThirdPersonGameMode`.
- `Content/Landing_Craft_2` is a marketplace vehicle art pack. Its `SM_Body` uses complex-as-simple collision, so it can serve as passenger collision but not as a physics hull.

## Unreal MCP

The project enables Epic's experimental `ModelContextProtocol`, `AllToolsets` and `LiveCodingToolset` plugins. `.mcp.json` connects Claude Code to the `unreal-mcp` server at `http://127.0.0.1:8000/mcp`, which exists only while the editor runs with the server started (Auto Start Server in Editor Preferences, or the console command `ModelContextProtocol.StartServer`). If it isn't connected, say so and fall back to editor steps; don't ask the user to start it for read-only questions the code can answer.

- **Discover, then call.** Only `list_toolsets`, `describe_toolset` and `call_tool` are listed. Read a toolset's schema with `describe_toolset` before calling its tools; it takes the full name that `list_toolsets` gives, such as `UMGToolSet.UMGToolSet`. The ones Raf uses most: `BlueprintTools` (`read_graph_dsl` to read a graph as text), `ObjectTools` (`get_properties`/`set_properties` on class defaults and placed actors), `SceneTools`, `ActorTools`, `AssetTools`, `EditorAppToolset` (PIE, screenshots) and `LogsToolset`.
- **Reading is free.** Inspect Blueprints, properties, actors, references and logs whenever it helps, instead of asking the user what an asset contains. `EditorAppToolset.CaptureEditorImage` returns a screenshot as base64 text: decode it to a PNG in the scratchpad and read that.
- **Widgets.** `UMGToolSet` reads and edits widget trees (`GetWidgets`, `AddWidget`, `WrapWidgets`, `RenameWidget`, `CompileWidgetBlueprint`). Its asset arguments are full object paths, like `/Game/UI/WBP_HUD.WBP_HUD`. Get property names from `ObjectTools.list_properties` before setting them: UMG's own are camelCase and Raf's C++ ones PascalCase. The user adjusts widgets by hand, so read a tree before editing it.
- **Instanced sub-objects** (input modifiers, Player Mappable Key Settings): `set_properties` creates one from a class path, as in `{"playerMappableKeySettings": {"refPath": "/Script/EnhancedInput.PlayerMappableKeySettings"}}`; read the property back for the new object's path, then set its fields. An array property must be sent whole, with unchanged elements as they read. Inline objects inside assets count as templates, so their properties must be `EditAnywhere`: `EditInstanceOnly` ones can't be set by the tools, or even shown in the details panel.
- **Edits need a recovery point.** Before changing assets or the level, list what will change and ask the user to save; MCP edits aren't always undoable. Treat any result that isn't an explicit success as a stop. Save changed assets with `AssetTools.save_assets` and list them so the user can commit them. Placed and removed level actors live in `__ExternalActors__` packages that saving the map alone doesn't write: save all (`save_assets` with an empty list), then check `git status`.
- **Blueprint components.** `ActorTools.add_component` with a Blueprint component as the owner attaches the new component under it; inherited C++ components are reached through the Blueprint's CDO (`BlueprintTools.get_default_object`). Setting `BodyInstance.CollisionProfileName` with `set_properties` stores the preset's name but doesn't apply it in the open editor (loading and PIE re-apply it), so also set `CollisionEnabled`, `ObjectType` and `CollisionResponses.ResponseArray` to match. Empty `ResponseArray` first: it won't swap to a different-sized list in one call.
- **Don't delete or move assets** unless the task asks for it: references to them break.
- **Mind PIE.** Check `IsPIERunning` before editing; editor tools misbehave during PIE. Starting or stopping PIE takes over the user's viewport, so say before doing it.
- **Live Coding from Claude.** `LiveCodingToolset` (enabled separately, since `AllToolsets` doesn't include it) has `CompileLiveCoding`, which compiles into the running editor and returns the compiler output. Use it instead of the Game-target compile check for changes that don't touch reflected members or class layouts. Those still need the editor closed and a full build, and Blueprint edits that depend on them wait for the restart. A patch lives only in the running editor: the DLL on disk stays old, so tell the user to build normally (in Rider, or the editor build) before the editor's next start.
- **A PIE smoke test isn't a playtest.** `StartPIE` uses the editor's Play settings, and `GetLogEntries` can read `LogRaf` afterwards, but the tools can't move a character. Gameplay still needs the user's test plan.
  - **Console commands.** Type them into the status bar's Cmd box with `SlateInspectorToolset`: `Observe` the `menu` that holds the "Cmd" combobox so its textbox gets a ref, `Click` that textbox, then `Type` with `submit`. In single-process PIE, `raf.Debug.ExecOn <PIE instance> <command>` (`Source/Raf/RafDebug.cpp`, editor only) runs a console command as another window's player (0 is the listen server's window), so one console can drive every player.
  - **Two players.** `PlayNumberOfClients` on `/Script/UnrealEd.Default__LevelEditorPlaySettings` (through `ObjectTools`) sets how many windows PIE opens. It's the user's setting: read it first and set it back afterwards.
  - **Slow in the background.** With Use Less CPU when in Background on, PIE that Claude starts while the user is in another app runs at a few frames per second, and the terrain takes about 40 s to fill. Wait for `the terrain around the players is ready` from `[host]` and `[client]` in the log, not for a fixed time.

## Code layout

- **One folder per gameplay system:** `Source/Raf/<System>/`, with a `README.md` covering its files, how it works, how to make content for it, testing, and what's not done yet. `Vehicles` and `Interaction` are the models.
- **Flat includes.** `Raf.Build.cs` adds every source folder to `PublicIncludePaths`, so includes look like `#include "RafVehicle.h"`. Add new folders to that list.
- **Naming.** Types put `Raf` after the engine prefix (`ARafVehicle`, `URafInteractorComponent`, `FRafInteractionPrompt`, `IRafInteractable`), and file names drop the engine prefix (`RafVehicle.h`). Console variables are `raf.<System>.<Name>`.
- **Features are components.** Characters and vehicles get features through components (`URafVehiclePassengerComponent`, `URafInteractorComponent`) rather than more code in `ARafCharacter`.
- **Comments.** Every `UPROPERTY` and `UFUNCTION` gets a `/** */` comment, which the editor shows as its tooltip. Inline comments say why, not what.
- **Logging:** the log category is `LogRaf`, declared in `Raf.h`.
- **Input and HUD.** `RafCharacter` binds Enhanced Input actions and routes them through public `Do*` functions (`DoMove`, `DoLook`, `DoJumpStart`/`DoJumpEnd`, `DoInteract`, `DoToggleInventory`), so touch UI can drive the same logic. New actions follow that pattern; one that must work without the pawn's input, like the in-game menu's (`ARafPlayerController::DoGameMenu`), binds on the controller instead. `RafPlayerController` adds input mapping contexts, the HUD and in-game menu widgets (`HUDWidgetClass`, `GameMenuWidgetClass`) and mobile touch controls for local players only, carries the inventory screen and the in-game menu (`URafInventoryScreenComponent`, `URafGameMenuComponent`, see UI), and uses `ARafPlayerCameraManager` for the field of view setting (see Settings). New actions players should be able to rebind need Player Mappable Key Settings (see Settings). `RafGameMode` drives the world save (see Save).
- **Template variants.** `Variant_Combat`, `Variant_Platforming` and `Variant_SideScrolling` came with the template. Each is a self-contained set (GameMode, PlayerController, Character, plus content and a level under `Content/Variant_*`). Their characters derive from `ACharacter`, not `ARafCharacter`, so they don't get `RafCharacter` additions such as vehicle boarding. Leave them alone unless asked.

## Vehicles (`Source/Raf/Vehicles`)

This is the core gameplay system. `Source/Raf/Vehicles/README.md` has the details; the cross-file essentials are below.

- **Collision is split.** The presets are defined in `Config/DefaultEngine.ini`:
  - `VehicleHull`: the simulated root body. It ignores pawns, Visibility, Camera and Interaction.
  - `VehiclePassenger`: query-only collision that characters walk on and traces hit.
  - `VehicleBoarding`: the overlap volume.

  Hull children with physics collision weld into the hull body; query-only children don't. Welding only passes up through primitives, so a scene component or a passenger mesh between a hull shape and the hull stops it (`ARafVehicle` warns at play start). Characters never touch the hull, so they can't push the vehicle.
- **Hull shape.** `Hull` is a `UStaticMeshComponent` by default, and only its mesh's simple collision is used (complex-as-simple meshes can't simulate). C++ subclasses swap its class with `ObjectInitializer.SetDefaultSubobjectClass<T>(ARafVehicle::HullComponentName)`; `ARafGreyboxVehicle` uses a `UBoxComponent`. So `GetHull()` returns a `UPrimitiveComponent*`.
- **Boarding.** `ARafVehicle`'s boarding volume calls `URafVehiclePassengerComponent::EnterVehicle`/`ExitVehicle` on characters that have that component (`ARafCharacter` does). While aboard, the character's movement component uses `bStayBasedInAir`, `bBaseOnAttachmentRoot` and `bBasedMovementIgnorePhysicsBase`, so jumps keep the vehicle's momentum. The settings are restored on exit.
- **Don't move character ticks to `TG_PostPhysics`.** Character movement already defers its based movement to a post-physics tick when the base simulates physics.
- **Test vehicle.** `ARafGreyboxVehicle` is a floating test room built in C++: gravity off, drag, and self-righting and back-and-forth motion from `URafVehicleTestMotionComponent`. Its Blueprint `BP_GreyboxVehicle` (`Content/Vehicles`, the one placed in `Lvl_ThirdPerson`) mounts two `BP_Thruster` attachments (see Vehicle parts) and turns the back-and-forth motion off. It's the current prototype of the submarine. Its sliding door at the back is the test interactable.
- **Networking today.** `ARafVehicle` replicates the hull's physics state with Predictive Interpolation and finer-than-default quantization. Every machine applies the vehicle's own forces (part thrust, the test motion's self-righting) from replicated state, so clients' hulls move as the server's does between updates. Each machine decides boarding locally from overlaps, and nothing about passengers is replicated.
- **Deferred on purpose (the user's call):** impact inertia, gravity alignment to vehicle tilt, and further multiplayer smoothing (Physics Prediction, async physics, resimulation). The user's smoothing idea for passengers is to position simulated proxies relative to the vehicle; the character movement component's `ReplicatedBasedMovement` already covers much of that.
- **Known gaps:** physics props, item drops, ragdolls and projectiles inside a vehicle hit the hull. There's no AI navigation on vehicles and no helm yet.

## Vehicle parts (`Source/Raf/VehicleParts`)

Engines and thrusters now, fins and turrets later. `Source/Raf/VehicleParts/README.md` has the details; the cross-file essentials are below.

- **Attachments are actors (the user's call).** Each attachment type is one Blueprint based on `ARafVehicleAttachment` (for example `BP_Thruster` in `Content/VehicleParts`), holding its parts, meshes and switch. Vehicles mount attachments with Child Actor components under the hull, with Set Owner ticked: the server spawns the attachment and it replicates to clients.
- **Not welded yet (the user's call).** Attachments add no shape or mass to the vehicle, so they must have no physics collision; `ARafVehicleAttachment` warns about it. The README's "Welding (not yet)" section lists what adding welding involves, including welding again on clients.
- **A part is a primitive with no shape** (`URafVehiclePartComponent`). Keep it a primitive so hull shapes can weld through it later.
  - It has its own replicated on/off state and health, and works fully until switched off or broken (the user's call).
  - Its switch (`URafPartSwitchComponent`) acts on the part above it directly, never through the vehicle (the user's call).
  - Point damage that hits a part's pieces goes to that part.
- **The vehicle collects its parts.** Every `ARafVehicle` has a `Parts` component. Each tick before physics, it collects the parts on the vehicle and on the actors attached to it. Parts don't register or tick on their own.
  - On the server, it applies the links and calls `UpdatePart`, which advances each part's replicated state.
  - On every machine, it adds each part's `GetForce` (newtons, ×100) to that machine's copy of the hull, so clients push the hull as the server does. `GetForce` must use only replicated state, or what every machine can work out.
- **Links are for remote controls (the user's call).** Control panels and helms (`IRafVehicleControl`; nothing implements it yet) will drive part inputs through `URafVehiclePartsComponent::Links`. Links name parts by ID: `PartId`, or `<mount>.<component>` such as `LeftEngine.Thruster`. Players will rewire links, so never wire a remote control to a part in code.
- **Mounting during play may come in the far future (the user's call).** Don't rule it out; attachments being actors and parts being collected keep it open. The README's "Spawning attachments during play" lists what spawning one must do to reach every player.

## Interaction (`Source/Raf/Interaction`)

Players look at interactables and press Interact. `Source/Raf/Interaction/README.md` has the details; the cross-file essentials are below.

- **Interface.** `IRafInteractable` has `CanInteract`, `GetInteractionPrompt`, `Interact`, `BeginFocus` and `EndFocus`, each taking the `URafInteractorComponent`. Blueprints can implement it, so call it through the `Execute_` functions and check `Implements<URafInteractable>()` instead of casting.
- **Interactables are usually components.** `URafInteractableComponent` (a scene component) covers the component it's attached to and everything under that component, and the one attached closest to a hit wins (`URafInteractionLibrary::FindInteractable`). One actor can carry several. Actors and primitives can implement the interface directly too.
- **Authority.** `URafInteractorComponent` (on `ARafCharacter`) traces only on the local player's machine. `Interact()` sends a reliable `ServerInteract` RPC; the server checks reach and `CanInteract`, then calls `Interact`, which changes replicated state. Interactables must be created in constructors or the Blueprint Components panel so the RPC can reference them, and their actor must have Replicates on, or clients never see the state change. Blueprint actors default to off; the interactable components log a warning on the server when that happens.
- **Aim.** The trace runs from the pawn's eyes along the camera direction, as the user chose, even though it sits about 60 cm above the screen center in third person. Don't change it to screen-center aim without asking.
- **Trace channel.** `Interaction` is `ECC_GameTraceChannel1` (`RafTraceChannel_Interaction`), default Block, and responds like Visibility. `Config/DefaultEngine.ini` makes pawn capsules, triggers, `VehicleHull` and `VehicleBoarding` ignore it, and defines an `InteractionVolume` preset that only it hits. New collision presets need an Interaction response.
- **HUD.** The prompt, `WBP_InteractionPrompt` (a `URafInteractionPromptWidget` subclass), sits in `WBP_HUD` (see UI) just up and right of the screen center. It finds the possessed pawn's interactor itself, so it works anywhere in a HUD. Focused interactables render into custom depth for a future outline material.

## Inventory (`Source/Raf/Inventory`)

Slot inventories for players and containers, owned by the server. `Source/Raf/Inventory/README.md` has the details; the cross-file essentials are below.

- **Model (the user's call).** Fixed slots holding stacks of one item each. `ARafCharacter` has two `URafInventoryComponent`s: `Inventory` (24 slots) and `Hotbar` (8). The hotbar is an inventory of its own, as in the user's old GnomeSim project. Added items top up matching stacks, then fill `Inventory`, and the hotbar takes the overflow (`PickupPriority`).
- **Items** are `URafItemDefinition` data assets in `Content/Inventory/Items` (primary asset type `RafItem`, always cooked). Slots hold `FRafItemStack` {Item, Count}.
- **Authority.** Only the server changes inventories. Players go through `URafInventoryUserComponent` on the pawn: each `Request` function sends a reliable server RPC with the item the client saw, and the server checks access (an own inventory, or the open container within `MaxContainerDistance`), the slots, the count and that the slot still holds that item.
- **Replication.** Slots are a plain replicated `TArray`, so the index is the slot and only changed slots are sent. Don't switch to a fast array: its order isn't guaranteed on clients. `bReplicateToOwnerOnly` (a `COND_Dynamic` condition) keeps player inventories private. The open container replicates to its player only, and `OnOpenContainerChanged` tells the UI.
- **Containers close on their own (the user's call).** The server closes a player's open container once their eyes are farther than `MaxContainerDistance` (400 cm) from it, not only when the player closes the screen. The UI must handle `OnOpenContainerChanged(null)` at any time.
- **Drops (physics is the user's call).** `ARafItemDrop` is a replicated stack lying in the world that simulates physics. Its `ItemDrop` collision preset blocks Interaction and lets characters and the camera pass through. Players pick drops up with Interact (it implements `IRafInteractable`), and whatever doesn't fit stays on the ground. They drop items with `RequestDropItem`, which the UI sends when a dragged stack is let go outside the inventory panels.
- **Deferred on purpose (the user's call):** how drops behave aboard vehicles. The solid hull pushes a drop out and decks are query only, so nothing aboard holds one yet.

## UI (`Source/Raf/UI`)

The HUD, the inventory screen, the in-game menu, and the inventory grids that show and move items. `Source/Raf/UI/README.md` has the details; the cross-file essentials are below.

- **HUD (the user's call).** `ARafPlayerController::HUDWidgetClass` holds `WBP_HUD` (`Content/UI`), a draft the user refines by hand, built from boxes and grids rather than canvases: the player's inventory panel on the left, the open container's in the remaining space, a hotbar at the bottom, and the interaction prompt. Its C++ base, `URafHUDWidget`, finds the panels by name (`PlayerInventoryPanel`, `ContainerInventoryPanel`) and shows them only while the inventory screen is open.
- **Inventory grids.** `URafInventoryGridWidget` (`WBP_InventoryGrid`) binds itself to its **Source**: the possessed pawn's Inventory or Hotbar, or the open container. It makes one `URafInventorySlotWidget` (`WBP_InventorySlot`) per slot and rebuilds them on `OnInventoryChanged`. The controls are the user's call: left drag carries the whole stack, right drag half, and Shift+click quick-moves. While dragging, the cursor carries just the icon and count, and the source slot stays highlighted. Letting go outside the panels drops the stack into the world (`URafHUDWidget` keeps stacks let go over a panel's background). Every move is a request through `URafInventoryUserComponent`; nothing is predicted.
- **Inventory screen (the user's call, as in GnomeSim).** It opens only with Tab (`DoToggleInventory`) or when the server opens a container for the player, and it stays open on the player's inventory when the container closes. `URafInventoryScreenComponent` on the player controller holds that state locally and doesn't replicate. It follows the possessed pawn's `URafInventoryUserComponent`, and closing the screen calls `RequestCloseContainer`. While it's open, input is Game and UI with the cursor showing, so players can still move.
- **In-game menu (the user's call).** Esc backs out one layer at a time: a drag (Slate cancels it, and the stack stays), the inventory screen, a menu page, then the menu. `WBP_GameMenu` sits on the left over a light blur, with Resume, Settings (the settings screen, see Settings), Leave Session and Quit Game; Leave and Quit always ask first. `URafGameMenuComponent` on the player controller holds its state locally, and holds back leaving the settings page while the settings screen asks about unapplied changes (`CanLeaveSettingsPage`). While it's open the pawn takes no input, and the game never pauses.
- **One owner for cursor and input.** `ARafPlayerController::UpdateUIInput` sets the input mode, the cursor and the pawn's input from both screens; the screens only hold state. A new screen should report its state the same way rather than call `SetInputMode` itself.
- **The UI holds no item state.** Inventories and the open container belong to Inventory; the UI reads them and sends requests through `URafInventoryUserComponent`.

## Online (`Source/Raf/Online`)

Players host from the main menu and friends join over Steam. `Source/Raf/Online/README.md` has the details; the cross-file essentials are below.

- **Steam pieces.** Online Subsystem Steam (OSSv1) plus the Steam Sockets net driver, configured in `Config/DefaultEngine.ini`. The net driver override is in `[/Script/Engine.GameEngine]` only, so PIE keeps the IP driver. App ID 480 (Spacewar) stands in until Raf has its own. Don't use the old `OnlineSubsystemSteam.SteamNetDriver`: in 5.8 it moved plugins and the old path silently falls back to IP.
- **No lobby list (the user's call).** Friends join through the Steam overlay ("Join Game" or an accepted invite) and invite with Shift+Tab. Players leave with the in-game menu's Leave Session (`URafSessionSubsystem::LeaveGame`) or by quitting. A host who leaves takes everyone back to their menus, which say "Host has left the game." (`ARafPlayerController::ClientReturnToMainMenuWithTextReason`). Sessions are friends-only Steam lobbies with no player cap by default (`URafOnlineSettings::MaxPlayers` 0; Steam caps a lobby at 250).
- **`URafSessionSubsystem`** (a game instance subsystem) hosts, joins and leaves. Its lobby settings are requirements, not tuning: `bUsesPresence` must equal `bUseLobbiesIfAvailable`, and `bShouldAdvertise` and `bAllowJoinInProgress` must stay on. It leaves the lobby whenever a standalone world loads, and the engine itself returns players to the menu on disconnect.
- **Steam never runs in PIE.** PIE uses the Null subsystem, so it stays the gameplay test. Steam tests need packaged builds on two PCs with two Steam accounts.
- **Map travel:** use seamless travel for any future `ServerTravel` (Steam Sockets issue UE-239936).

## Settings (`Source/Raf/Settings`)

The settings screen, `WBP_Settings`, has Graphics and Controls tabs and shows in the in-game menu and the main menu. `Source/Raf/Settings/README.md` has the details; the cross-file essentials are below.

- **Engine systems, subclassed.** Graphics are `URafGameUserSettings` (a `UGameUserSettings`, named by `GameUserSettingsClassName` in `Config/DefaultEngine.ini`), one per PC in `GameUserSettings.ini`. Controls are `URafInputUserSettings` (an `UEnhancedInputUserSettings`, named by `UserSettingsClass` in `Config/DefaultInput.ini`), one per local player in the SaveGame slot `EnhancedInputUserSettings`. Nothing replicates.
- **The screen's model (the user's call).** Changes wait for Apply; Revert drops them; Reset to Defaults loads the shown tab's defaults. Leaving with unapplied changes asks Apply, Discard or Cancel. A new window mode or resolution reverts after 15 s unless kept. Binding a key that another slot uses unbinds it there, with a note.
- **Hosts call `BeginEditing` when they show the screen and `RequestLeave` before hiding it.** A new place that shows the screen must do both.
- **Rebindable keys come from the input assets.** A mapping is rebindable when it has Player Mappable Key Settings with a name: on the Input Action (`IA_Jump`, `IA_Interact`, `IA_ToggleInventory`), or per mapping in `IMC_Default` for the four move directions. Gamepad mappings of those actions are Ignore Settings, and Esc stays fixed. `IMC_Default` is registered with every player's user settings by `DefaultMappingContexts` in `Config/DefaultInput.ini`. A new action that players should rebind needs the same settings.
- **Look sensitivity and invert Y** are the Raf Look Settings modifier (`URafLookSettingsModifier`) on `IA_MouseLook` (Device Mouse) and `IA_Look` (Device Gamepad). A new look action needs it too.
- **Field of view** is applied by `ARafPlayerCameraManager` (`ARafPlayerController`'s default camera manager) as a ratio to the camera's own FOV, so gameplay FOV changes still work.
- **Window mode and resolution never apply in the editor:** in PIE they'd resize the editor's own window. They save, and apply in Standalone and packaged games. Other graphics settings apply in PIE and stay on the editor viewport.

## World (`Source/Raf/World`)

The endless terrain, generated at runtime from a seed. `Source/Raf/World/README.md` has the details; the cross-file essentials are below.

- **Design (the user's call).** Each new world gets its own seed, and a saved world keeps it (see Save). The world is endless and static: nothing digs into it or builds onto it. Caves are tunnels along the edges of a 3D Voronoi diagram, from just below the ground down without end. 12% of the cells are hollow halls that the tunnels lead into, under a roof of rock that keeps the seafloor whole. Chunks are cubes, so the world has no top or bottom, and they sample caves on a world-aligned 2 m grid. There's no distant terrain: the world ends at the generation radius, a sphere around each player, and fog hides the edge. The user then asked for 500 m with full detail within 200 m: `BP_WorldGenerator` generates within 500 m in 64 m chunks (the generator placed in `Lvl_WorldGenTest` overrides that to 128 m), with far chunks past 200 m (see below), and the level's fog is thinned to match. The rock is sharp and faceted: 4 m cells, flat shading, and ridged cave walls, with the seafloor left smooth.
- **Only the seed replicates.** `ARafWorldGenerator` is abstract; its Blueprint `BP_WorldGenerator` (`Content/World`) is what gets placed in a level, and it's always relevant. The server picks `Seed` at play start, the saved world's seed first, and every machine builds identical chunks from it.
- **The generator is a thin actor.** `ARafWorldGenerator` holds the settings and the seed, and each frame runs the parts: `RafTerrainStreaming` works out which chunks are wanted, `FRafTerrainChunks` keeps, builds and swaps them, `RafTerrainChunkComponent` makes their components, and `FRafTerrainSurfaces` (Biomes) compiles the biomes and sets up the material. Keep tunables as `UPROPERTY`s on the generator, where `BP_WorldGenerator` and placed generators keep their values.
- **Keep generation deterministic.** It uses only the seed, the settings and positions. It has its own seeded double-precision noise (`RafTerrainNoise.h`, not `FMath::PerlinNoise`), builds each chunk on one thread, and does no GPU work. The terrain settings, `ChunkSize` and `CellSize` must be the same on every machine, and so must the build: the editor compiles with precise floating point and packaged games with fast, so their terrain can differ slightly.
- **Chunks are Static `UDynamicMeshComponent`s** with `BlockAll` collision, and each machine builds its own.
  - Every machine names a chunk's component after its coordinates (`TerrainChunk_X_Y_Z`) and makes it addressable by name. A reference to a chunk, such as the ground under a character, then arrives as the receiving machine's own copy, or stays empty until that machine has built it.
  - Removing a chunk renames its component first, to free the name.
  - `ARafCharacter::PreReplication` leaves static ground that can't be referenced by name out of a character's replicated base. It's a safety net for other ground made at runtime.
  - Don't make chunks Movable. A new collision preset that should stand on terrain must block WorldStatic.
- **Far chunks.** Past `DetailRadius`, local players see far chunks: twice as wide, with cells twice as big.
  - They have no collision and no network name, so everything stands on near chunks. Near chunks reach as far as the smaller of `DetailRadius` and `GenerationRadius`; keep that at least the distance characters replicate at (150 m).
  - Each block, one far chunk wide, shows its far chunk or all its near chunks, and swaps only once the other side is ready.
  - Far chunks hang skirts into the rock to hide cracks, and split their triangles before painting, so the biomes' patterns keep their scale.
- **No Kill Z.** The caves go down without end, so `Lvl_WorldGenTest` has World Settings > Enable World Bounds Checks off; the engine's default Kill Z (about 10.5 km down) would destroy players, vehicles and drops, and the save would keep a lost vehicle gone. A new level with a world generator needs it off too.
- **Who generates where.** Every machine generates visible terrain around its own players and collision-only terrain around every vehicle. The server also keeps collision-only terrain around every other player. Each radius is a sphere: what's above and below counts too.
- **Underwater lighting (the user's call).** `Lvl_WorldGenTest` has no sun, sky atmosphere or clouds. A Sky Light with a uniform grey cubemap (Specified Cubemap, `GrayTextureCube`) gives a faint dark blue-green fill, and its Post Process Volume's Lumen Skylight Leaking 1 carries it into caves and interiors. The fog has the same tint, and exposure is fixed project-wide. `Lvl_ThirdPerson` keeps its daylight. The World README's Setting it up lists the values.
- **The deep world is next after the biomes (the user's call):** large-scale depth in the terrain (shelves, drop-offs, trenches, about 1–2 km deep).
- **Generation by layers is underway (the user's call, 2026-11-14).** Layers are kinds of generated data, each with its own grid, key and distance, built as pure functions of the seed, the settings and earlier layers; stages are the ordered steps inside a layer that create or modify its data. Phases 0–2 are built: `raf.World.HashArea`, a cave grid worked out only where it's read, the recipe (`FRafWorldRecipe`, whose hash each machine logs, since only the seed replicates), and the first layer, cave sites (`FRafCaveSites`). Each layer belongs to the part of the terrain field that uses it, and the field lists them (`FRafTerrainField::GetLayers`). Each keeps its pieces in a `TRafLayerCache` that any thread may fill, never locked while building, with the first piece kept winning, so a piece must depend only on its key and earlier layers (`raf.World.Verify` checks). A change that should leave the terrain as it was must reproduce the World README's hash baselines (mesh, shading and paint). They were recorded on the Mac's editor build, and other builds haven't been compared with them, so a difference on another build isn't necessarily a regression: on another build, run the baseline commands there before the change and compare after. The README's "Plan: generation by layers" has the pipeline, the phases and the open decisions.

## Biomes (`Source/Raf/Biomes`)

Depth zones, biomes and the surfaces that paint the terrain. `Source/Raf/Biomes/README.md` has the details; the cross-file essentials are below.

- **Design (the user's call).** Depth zones (shallows down to abyss) hold everywhere, and within a zone the Temperature and Richness maps pick one of its biomes. Caves have biomes of their own. The look is realistic. Biomes change surfaces only, not the terrain's shape. Phase 1 (data, painting, greybox look, debug views) is built; the realistic material, water by depth and the deep world come next.
- **Only the seed replicates.** `ARafWorldGenerator::BiomeLibrary` (`Content/Biomes/DA_BiomeLibrary`) is compiled with the seed into an `FRafBiomeField` on every machine, so the library must be the same on every machine. Keep it deterministic like the terrain: Raf's noise in double precision, equal weights ordered by index, and seeds from asset names rather than list order.
- **Chunks are painted.** Worker threads paint each chunk as they build it (`RafTerrainPainter::PaintChunk`, next to `FRafBiomeField::MakePoint`, which must match it): each triangle names its four strongest surface table columns in UV1 and UV2, the same at all three corners, with weights in vertex color. Repainting changes only those, never collision. The generator's `FRafTerrainSurfaces` gives the terrain material the surface table through the parameters `SurfaceTable` and `SurfaceTableWidth`, which are an API like reflected names.
- **Ask the subsystem.** `URafBiomeSubsystem` (`GetBiomeAt`, `GetSurfaceAt`, `GetDepth`, `GetDepthZoneNameAt`) gives the same answers on every machine, so server RPCs can check a client's claims about a place with it. Pass full positions: depth matters.
- **Surface rules run in C++**, so gameplay gets what's drawn. After editing biome assets during PIE, `raf.Biomes.Rebuild` repaints; `raf.Biomes.View` shows surfaces, biomes, zones or caves in debug colors.

## Save (`Source/Raf/Save`)

The world save: the host's world keeps its actors and players between sessions. `Source/Raf/Save/README.md` has the details; the cross-file essentials are below.

- **The host owns it (the user's call).** Only the server reads and writes it, one file per world: `Saved/SaveGames/Worlds/<world>/World.sav`. Player records live in the host's world, keyed by platform ID; in development builds `URafLocalPlayer` sends a stable test key (`PIE-<window>`), since PIE IDs change every run. Clients get the restored state through replication, like late joiners.
- **Which world (the user's call).**
  - The main menu's Host starts a new world, `World_<n>`, kept alongside the others.
  - Load lists the saved worlds (`URafSaveSubsystem::ListWorlds`) and hosts the one picked on its own map (`URafSessionSubsystem::HostWorld`). The travel URL's `World` option names it.
  - PIE playing a map directly continues that map's own world (`PIE_<map>`, marked `bPIEWorld` and left out of the Load list), unless the per-user Editor Preferences > General > Raf Save > Save In PIE is off.
- **What's saved.**
  - Actors with a `URafSaveComponent` (`ARafVehicle` and `ARafItemDrop` have `Save`): transform, the root's physics velocities, and the SaveGame fields of the actor, its components and its attachments.
  - Placed actors that were destroyed stay destroyed.
  - Players: their place, relative to their vehicle when aboard, their view, and their pawn's SaveGame fields (`Inventory`, `Hotbar`).
  - The world generator's seed.
- **Waiting for ground.** In levels with a world generator, restored characters and gravity bodies are held still until a trace finds ground under them, because the terrain's collision exists only a little after play starts. A vehicle deck counts as ground. The wait's tunables are in Project Settings > Game > Raf Save.
- **New persistent state gets the `SaveGame` flag**, including members of saved structs. After a load, the object does what its RepNotify does on clients, in `IRafSaveable::OnRafLoaded`, since C++ RepNotifies don't run on the server.
- **Saves refer to names, like assets do:** SaveGame field names, component and mount names, placed actors' names, item and class paths. Renaming one drops that state from existing saves unless a `[CoreRedirects]` entry covers it.
- **`ARafGameMode` drives it.**
  - `InitGame` opens the world.
  - `PlayerCanRestart` holds players until `StartPlay` has restored it, because the engine spawns the host's pawn before `BeginPlay`.
  - `RestartPlayer` spawns returning players at their saved place.
  - `ARafPlayerController::Destroyed` stores a player's record while the pawn is still possessed. By `Logout` a leaving client's pawn is gone. When PIE stops or the game quits, the host's own controller is destroyed before the world closes.
  - It saves on the autosave timer (`AutosaveInterval`), when a player leaves, and when the world begins tearing down.
- **Not done yet:** deleting or renaming worlds, saving the terrain settings with a world, and holding new (not restored) players until their ground exists.

## Multiplayer

Players host and join over Steam (see Online). Vehicles replicate their physics state with Predictive Interpolation and apply their own forces on every machine (see Vehicles), and interaction is networked: `URafInteractorComponent` sends a Server RPC, and interactables replicate their state (`bInteractionEnabled`, `URafToggleInteractableComponent::bIsOn`). Inventories and item drops are server-owned and replicated, with requests checked by the server (see Inventory). Vehicle attachments replicate, and their parts run on the server and replicate their on/off state, health and thrust, which every machine pushes the hull with (see Vehicle parts). The world generator replicates only its seed, and every machine builds the same terrain and biomes from it (see World and Biomes). The world save runs only on the server, and what it restores reaches clients through those replicated properties (see Save). Nothing else is networked yet.

Before writing a gameplay feature, decide and state what runs on the server, on the owning client and on every machine, what replicates, and how a client that joins late gets the current state. Then:
- **State lives in replicated properties** (`Replicated` or `ReplicatedUsing`), not multicast RPCs, which late joiners and clients outside relevancy range miss. Multicasts are for one-off cosmetic events.
- **The host is a player too.** C++ RepNotifies don't run on the server, so when the server changes a value it runs the same reaction itself: `URafToggleInteractableComponent::SetIsOn` broadcasts `OnToggled`, just like `OnRep_IsOn`.
- **Clients send intent; the server decides.** Server RPCs re-check what the client claims (reach, `CanInteract`, ownership) before changing state, as `URafInteractorComponent::InteractWith` does.
- **RPCs need an owner.** Server RPCs go through actors the client owns (its pawn, controller or player state), from components that replicate.
- **Use the right check.** `HasAuthority()` gates gameplay state; `IsLocallyControlled()` or `IsLocalPlayerController()` gates input, HUD, camera and cosmetics. The host passes both.
- **Forces on replicated physics bodies run on every machine** when they follow from replicated state, as part thrust does. Predictive Interpolation corrects clients gently, but it can't predict a force only the server applies, so that force reaches clients late, through correction.
- **Vehicles move under everything.** Store positions that must outlast a frame relative to the vehicle, attach or base anything spawned or dropped aboard to it, and give server checks slack for its motion, like `ServerDistanceTolerance`.
