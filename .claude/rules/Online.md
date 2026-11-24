---
paths:
  - "Source/Raf/Online/**"
  - "Source/Raf/RafPlayerController.*"
  - "Source/Raf/UI/RafGameMenuWidget.*"
  - "Config/DefaultEngine.ini"
  - "Config/DefaultGame.ini"
  - "Raf.uproject"
---

# Online

- **The user's call:** no lobby list. Friends join through the Steam overlay ("Join Game" or an accepted invite) and invite with Shift+Tab. Lobbies are friends-only, with no player cap by default (`URafOnlineSettings::MaxPlayers` 0; Steam allows 250).
- **Main menu:** `Lvl_MainMenu` overrides the game mode with `BP_MainMenuGameMode`.
- **Steam:** Online Subsystem Steam (OSSv1) and the Steam Sockets net driver, set in `Config/DefaultEngine.ini`, with app ID 480 (Spacewar) until Raf has its own. The driver override is in `[/Script/Engine.GameEngine]` only, so single-process PIE keeps the IP driver. Don't use the old `OnlineSubsystemSteam.SteamNetDriver`: in 5.8 it silently falls back to IP.
- **`URafSessionSubsystem`** hosts, joins and leaves. Its lobby settings are requirements: `bUsesPresence`, `bUseLobbiesIfAvailable`, `bShouldAdvertise` and `bAllowJoinInProgress` stay on.
- **Testing:** single-process PIE uses the Null subsystem and stays the gameplay test. Separate-process PIE and Standalone start Steam while the Steam client runs, unless given `-nosteam`. Steam tests need the same packaged build on two PCs of the same platform, with two Steam accounts.
- **Travel:** seamless for any `ServerTravel` (Steam Sockets issue UE-239936); it keeps no player records yet.
