# Online

Players host a game from the main menu, and Steam friends join through the Steam overlay: "Join Game" in the friends list, or by accepting an invite. There's no lobby list. Without Steam (and in PIE) the game uses the Null online subsystem, which only allows LAN and direct IP connections.

## Files

| File | What it is |
|---|---|
| `RafSessionSubsystem` | Game instance subsystem that hosts, joins and leaves sessions, and turns network failures into a message for the menu. |
| `RafOnlineSettings` | Project Settings > Game > Raf Online: the map Host opens, and the player cap. |
| `RafMainMenuWidget` | Base class for the main menu widget: Host, Settings and Quit buttons, a status line, and the settings panel. |
| `RafMainMenuPlayerController` | Shows the menu on the main menu level, and hands input back to the game when the level unloads. |

## How it works

### Steam pieces

- **Online Subsystem Steam** (OSSv1) provides identity, lobbies and the overlay. UE 5.8 has no OSSv2 Steam plugin.
- **The Steam Sockets net driver** carries game traffic P2P over Steam's relay network, so hosts need no port forwarding and players' IPs stay hidden.
- **A session is a Steam lobby.** The lobby stores the host's Steam ID, and clients connect to `steam.<SteamID64>:7777`, which only Steam Sockets can reach. Steam's other session type (a game server) is broken for listen servers in 5.8.

The config is in `Config/DefaultEngine.ini`:

| Setting | Why |
|---|---|
| `[OnlineSubsystem] DefaultPlatformService=Steam` | Steam is the online platform. The engine falls back to Null when Steam isn't running. |
| `[OnlineSubsystemSteam] bEnabled`, `SteamDevAppId=480` | Turns Steam on. 480 is Valve's Spacewar test app; replace it with Raf's own App ID. Non-Shipping builds write `steam_appid.txt` next to the executable. |
| `[OnlineSubsystemSteam] bUseSteamNetworking=false` | Keeps Windows sockets as the default socket subsystem, so IP drivers keep working while Steam runs. Steam Sockets uses its own sockets either way. |
| `[/Script/Engine.GameEngine] NetDriverDefinitions` | The game net driver is Steam Sockets, with the IP driver as fallback. It's set for `GameEngine` only, so the editor and PIE keep the IP driver. |

Don't use `OnlineSubsystemSteam.SteamNetDriver` from older tutorials. In 5.8 that driver moved to the `SocketSubsystemSteamIP` plugin and uses Valve's deprecated P2P API, and the old class path silently falls back to the IP driver.

### Session settings

`URafSessionSubsystem::StartCreate` sets these, and Steam needs each of them:
- **`bUsesPresence` and `bUseLobbiesIfAvailable` both true.** That makes the session a Steam lobby; Steam fails create and join when the two differ.
- **`bShouldAdvertise`,** or the lobby is private.
- **`bAllowJoinViaPresence`, `bAllowJoinViaPresenceFriendsOnly` and `bAllowInvites`** make a friends-only lobby. Friends get "Join Game", invites work, and the lobby never shows in lobby searches.
- **`bAllowJoinInProgress`,** or Steam marks the lobby unjoinable after the first member change.
- **`NumPublicConnections`** is Max Players, or 250 (Steam's lobby limit) when Max Players is 0.
- **`bIsLANMatch`** is set on the Null subsystem only.

### Who runs what

| Where | What happens |
|---|---|
| Host | `HostGame` creates the lobby, then opens Game Map with `?listen?MaxPlayers=N`. `AGameSession` registers players with the session and turns away players past Max Players ("Server full."). |
| Joining machine | Steam reports "Join Game" and accepted invites as `OnSessionUserInviteAccepted`. The subsystem leaves its current session, joins the lobby, and travels to the host with `UGameInstance::ClientTravelToSession`. |
| Every machine | Session state is local to each machine and isn't replicated. Gameplay replication is unchanged: late joiners get the world's state from replicated properties. |

### Joining

- **While the game runs:** "Join Game" in the friends list, or accepting an invite in Steam chat. It works from the menu, from your own hosted game (your guests return to their menus), and from another host's game.
- **Cold start:** if the game isn't running, Steam starts it with `+connect_lobby <lobby ID>`. The Steam subsystem holds that invite until a handler is bound, and `HandlePostLoadMap` binds it once the first map (the menu) has loaded and there's a player controller to travel with. In non-Shipping builds the engine also logs "Can't Find URL" for that argument, which is harmless.
- Join requests that arrive while a game is being created, joined or loaded are ignored, with a log line.
- The engine's `UOnlineSessionClient` would handle invites too, but in 5.8 its join never completes (it doesn't register its join-complete delegate), so Raf doesn't use it.

### Leaving and failures

- Players leave with Leave Session in the in-game menu (`Source/Raf/UI`), which calls `LeaveGame`, or by quitting the game.
  - **A host who leaves** takes everyone along: `AGameModeBase::ReturnToMainMenuHost` sends each guest back with "Host has left the game.", then the host. `ARafPlayerController` hands that reason to `SetReturnReason`, so the guest's menu shows it.
  - **A guest who leaves** goes back to the menu, and the host plays on.
  - **A host who quits** drops every client to the menu with "Lost connection to the host."
- On the way back to the menu, a connection failure doesn't replace the reason: a guest can lose the connection to a leaving host just before its menu loads.
- The engine already sends a client to the default map (the menu) when its connection is lost, times out or never connects, and sends a host there when it can't listen. `HandleNetworkFailure` and `HandleTravelFailure` only record the message for the menu.
- The engine doesn't leave the Steam lobby, though. Whenever a standalone world loads while a session exists, `HandlePostLoadMap` destroys the session, so every way back to the menu leaves the lobby. Otherwise Steam hands the lobby to a remaining member, and friends could still try to join a game that's gone.
- A guest's connection failing on the host is only logged, and the host keeps playing.

### Status text

`GetStatusText` returns what's happening ("Creating game...", "Joining game...") or why the last game ended. When there's nothing to report and Steam isn't running, it says "Steam isn't running, so friends can't join." The menu disables Host while `IsBusy` is true and shows the text in `StatusText`.

## Content

| Asset | Setup |
|---|---|
| `Content/Online/Lvl_MainMenu` | Empty level with a Player Start. World Settings > GameMode Override: `BP_MainMenuGameMode`. It's the Game Default Map. |
| `Content/Online/BP_MainMenuGameMode` | Parent `GameModeBase`. Default Pawn Class: None. Player Controller Class: `BP_MainMenuPlayerController`. |
| `Content/Online/BP_MainMenuPlayerController` | Parent `RafMainMenuPlayerController`. Menu Widget Class: `WBP_MainMenu`. |
| `Content/Online/WBP_MainMenu` | Parent `RafMainMenuWidget`. Buttons named `HostButton`, `SettingsButton` and `QuitButton`, each with a text label, and a TextBlock named `StatusText`. `SettingsPanel` (a Border anchored to the whole screen, above the buttons, Collapsed) holds a title, `SettingsScreen` (`WBP_Settings`, see `Source/Raf/Settings/README.md`) and `SettingsBackButton`. Settings shows the panel; Back and Esc hide it, asking first about unapplied changes. |

Project Settings > Game > Raf Online has **Game Map** (`Lvl_ThirdPerson`) and **Max Players** (0 means no limit, up to 250). The editor's startup map stays `Lvl_ThirdPerson`, so PIE starts in the world as before.

## Testing

- **Steam never runs in PIE.** PIE uses the Null subsystem and the IP driver, so "Play As Listen Server" works as before but can't test Steam. "Standalone Game" and packaged builds run Steam when the Steam client is running.
- **The menu in PIE:** play `Lvl_MainMenu` and press Host, and the world opens as a listen server on the Null subsystem. In "Play As Listen Server" mode the other PIE windows start out connected to the first window's menu, so pressing Host in one of them drops that connection. Test joining with Standalone instances instead.
- **One PC, no Steam:** run two Standalone instances with `-nosteam` (Editor Preferences > Level Editor > Play > Additional Launch Parameters). On A, press Host. On B, open the console and run `open 127.0.0.1`. When A closes, B returns to the menu with "Lost connection to the host." When A uses Leave Session instead, B's menu says "Host has left the game."
- **Leaving in PIE:** in "Play As Listen Server", Leave Session on a client takes that window to the main menu while the host plays on. On the host, it takes every window there.
- **Steam needs two PCs and two Steam accounts that are friends.** Steam ignores lobby events for your own lobby, and P2P to yourself doesn't work. Run the same packaged Development build on both. A build-ID mismatch hides the lobby, and the joiner logs "Couldn't read the game to join".
  1. A: Host. B: Steam friends list > A > Join Game.
  2. A: Shift+Tab > Friends > B > Invite to Game. B accepts in Steam chat.
  3. A quits. B returns to the menu with the message. Rejoin, then A uses Leave Session: B returns with "Host has left the game.", and the lobby is gone from B's friends list.
  4. **Cold start:** with App ID 480, Steam would start Spacewar instead of Raf. So start B with `Raf.exe +connect_lobby <ID>`, using the ID from A's log line "Hosting session <ID>".
- `raf.Online.Debug 1` also prints session events on screen. All of them go to `LogRaf` with an `Online:` prefix.

## Not done yet

- **Raf's own App ID.** With it, a cold-start "Join Game" starts Raf. Shipping builds can't relaunch themselves through Steam with this installed engine, so players start them from Steam.
- **Steam auth and ownership checks:** add `[PacketHandlerComponents] +Components=OnlineSubsystemSteam.SteamAuthComponentModuleInterface`.
- **An Invite button** in the in-game menu (`IOnlineExternalUI::ShowInviteUI`). Shift+Tab invites for now.
- **Map changes.** Use seamless travel for `ServerTravel`: Steam Sockets has a known listen-socket issue on hard server travel (UE-239936).
- **Voice chat, rich presence text, and an in-game friends list.**
