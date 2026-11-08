#include "RafSessionSubsystem.h"
#include "RafOnlineSettings.h"
#include "RafSaveSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
#include "OnlineSubsystemUtils.h"
#include "UObject/UObjectGlobals.h"
#include "Raf.h"

namespace RafSessionPrivate
{
	TAutoConsoleVariable<bool> CVarDebugOnline(
		TEXT("raf.Online.Debug"),
		false,
		TEXT("Prints session events (hosting, joining, leaving, network failures) on screen as well as to LogRaf."));

	/** Steam's limit on lobby members, used as the lobby size when MaxPlayers is 0 (no limit) */
	constexpr int32 SteamMaxLobbyMembers = 250;

	/** How long debug messages stay on screen */
	constexpr float DebugMessageSeconds = 10.0f;

	/** Logs a session event, and prints it on screen while raf.Online.Debug is on */
	void Report(bool bWarning, const FString& Message)
	{
		if (bWarning)
		{
			UE_LOG(LogRaf, Warning, TEXT("Online: %s"), *Message);
		}
		else
		{
			UE_LOG(LogRaf, Log, TEXT("Online: %s"), *Message);
		}

		if (CVarDebugOnline.GetValueOnGameThread() && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(INDEX_NONE, DebugMessageSeconds, bWarning ? FColor::Orange : FColor::Cyan, Message);
		}
	}

	/** Returns the menu text for a failed join */
	FText GetJoinFailureText(EOnJoinSessionCompleteResult::Type Result)
	{
		switch (Result)
		{
		case EOnJoinSessionCompleteResult::SessionIsFull:
			return NSLOCTEXT("RafOnline", "SessionFull", "That game is full.");
		case EOnJoinSessionCompleteResult::SessionDoesNotExist:
			return NSLOCTEXT("RafOnline", "SessionGone", "That game has ended.");
		case EOnJoinSessionCompleteResult::CouldNotRetrieveAddress:
			return NSLOCTEXT("RafOnline", "NoHostAddress", "Couldn't reach the host.");
		default:
			return NSLOCTEXT("RafOnline", "JoinFailed", "Couldn't join the game.");
		}
	}

	/** Returns true for failures to create or open a net driver, as opposed to failures of a connection */
	bool IsNetDriverFailure(ENetworkFailure::Type FailureType)
	{
		return FailureType == ENetworkFailure::NetDriverAlreadyExists
			|| FailureType == ENetworkFailure::NetDriverCreateFailure
			|| FailureType == ENetworkFailure::NetDriverListenFailure;
	}
}

void URafSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// the invite handler is bound in HandlePostLoadMap, once there's a player controller to travel with
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &URafSessionSubsystem::HandlePostLoadMap);

	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &URafSessionSubsystem::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &URafSessionSubsystem::HandleTravelFailure);
	}
}

void URafSessionSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);

	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}

	if (const IOnlineSessionPtr InviteSessions = InviteSessionInterface.Pin())
	{
		InviteSessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteAcceptedHandle);
	}

	if (const IOnlineSessionPtr Sessions = GetSessionInterface())
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	}

	Super::Deinitialize();
}

void URafSessionSubsystem::HostGame()
{
	const URafOnlineSettings* const Settings = GetDefault<URafOnlineSettings>();
	if (Settings->GameMap.IsNull())
	{
		RafSessionPrivate::Report(true, TEXT("Can't host: set Game Map in Project Settings > Game > Raf Online."));
		SetStatus(NSLOCTEXT("RafOnline", "NoGameMap", "Can't host: no game map is set."));
		return;
	}

	// a new world every time, kept alongside the saved ones
	StartHosting(URafSaveSubsystem::MakeNewWorldId(), Settings->GameMap.ToSoftObjectPath().GetLongPackageName());
}

void URafSessionSubsystem::HostWorld(const FString& WorldId)
{
	FRafWorldInfo Info;
	if (!URafSaveSubsystem::GetWorldInfo(WorldId, Info))
	{
		RafSessionPrivate::Report(true, FString::Printf(TEXT("Can't host world '%s': its save can't be read."), *WorldId));
		SetStatus(NSLOCTEXT("RafOnline", "WorldUnreadable", "Couldn't read that world's save."));
		return;
	}

	// a world plays on the map it was made on; older saves without one use the game map
	FString MapPackage = Info.MapPackage;
	if (MapPackage.IsEmpty())
	{
		const URafOnlineSettings* const Settings = GetDefault<URafOnlineSettings>();
		if (Settings->GameMap.IsNull())
		{
			RafSessionPrivate::Report(true, TEXT("Can't host: set Game Map in Project Settings > Game > Raf Online."));
			SetStatus(NSLOCTEXT("RafOnline", "NoGameMap", "Can't host: no game map is set."));
			return;
		}

		MapPackage = Settings->GameMap.ToSoftObjectPath().GetLongPackageName();
	}

	StartHosting(WorldId, MapPackage);
}

void URafSessionSubsystem::StartHosting(const FString& WorldId, const FString& MapPackage)
{
	if (State == ERafSessionState::Creating || State == ERafSessionState::Joining || State == ERafSessionState::Travelling)
	{
		RafSessionPrivate::Report(true, TEXT("Ignoring Host: already creating, joining or loading a game."));
		return;
	}

	if (!GetSessionInterface())
	{
		RafSessionPrivate::Report(true, TEXT("Can't host: there's no online subsystem."));
		SetStatus(NSLOCTEXT("RafOnline", "NoOnlineSubsystem", "Can't host: online services aren't available."));
		return;
	}

	JoinAfterDestroy.Reset();
	HostWorldId = WorldId;
	HostMapPackage = MapPackage;

	// only one game session can exist, so leave the current one first
	if (State == ERafSessionState::Destroying || HasSession())
	{
		bHostAfterDestroy = true;
		if (State != ERafSessionState::Destroying)
		{
			RafSessionPrivate::Report(false, TEXT("Leaving the current session before hosting."));
			StartDestroy();
		}
		return;
	}

	StartCreate();
}

void URafSessionSubsystem::LeaveGame()
{
	if (IsBusy())
	{
		RafSessionPrivate::Report(true, TEXT("Ignoring Leave: already creating, joining, leaving or loading a game."));
		return;
	}

	UGameInstance* const GameInstance = GetGameInstance();
	UWorld* const World = GameInstance->GetWorld();
	if (!World)
	{
		return;
	}

	if (World->GetNetMode() == NM_ListenServer)
	{
		if (AGameModeBase* const GameMode = World->GetAuthGameMode())
		{
			// sends each guest back with "Host has left the game.", then the host, through ARafPlayerController::ClientReturnToMainMenuWithTextReason
			RafSessionPrivate::Report(false, TEXT("Leaving the game as host. Every guest goes back to their menu."));
			GameMode->ReturnToMainMenuHost();
			return;
		}
	}

	RafSessionPrivate::Report(false, World->GetNetMode() == NM_Client ? TEXT("Leaving the host's game.") : TEXT("Leaving the game."));
	SetReturnReason(FText::GetEmpty());
	GameInstance->ReturnToMainMenu();
}

void URafSessionSubsystem::SetReturnReason(const FText& Reason)
{
	bReturningToMenu = true;
	SetStatus(Reason);
}

bool URafSessionSubsystem::IsBusy() const
{
	return State != ERafSessionState::Idle;
}

FText URafSessionSubsystem::GetStatusText() const
{
	if (!StatusText.IsEmpty())
	{
		return StatusText;
	}

	// the Null subsystem means Steam isn't running: hosting still works, but only for LAN and direct IP connections
	const UGameInstance* GameInstance = GetGameInstance();
	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GameInstance ? GameInstance->GetWorld() : nullptr);
	if (!OnlineSubsystem || OnlineSubsystem->GetSubsystemName() == NULL_SUBSYSTEM)
	{
		return NSLOCTEXT("RafOnline", "SteamOffline", "Steam isn't running, so friends can't join.");
	}

	return FText::GetEmpty();
}

IOnlineSessionPtr URafSessionSubsystem::GetSessionInterface() const
{
	// the world picks this game instance's own online subsystem in PIE
	const UGameInstance* GameInstance = GetGameInstance();
	return Online::GetSessionInterface(GameInstance ? GameInstance->GetWorld() : nullptr);
}

FUniqueNetIdRepl URafSessionSubsystem::GetLocalUserId() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	const ULocalPlayer* LocalPlayer = GameInstance ? GameInstance->GetFirstGamePlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetPreferredUniqueNetId() : FUniqueNetIdRepl();
}

bool URafSessionSubsystem::HasSession() const
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	return Sessions && Sessions->GetNamedSession(NAME_GameSession) != nullptr;
}

bool URafSessionSubsystem::IsOwnWorld(const UWorld* World) const
{
	return !World || World->GetGameInstance() == GetGameInstance();
}

void URafSessionSubsystem::SetState(ERafSessionState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		OnStatusChanged.Broadcast();
	}
}

void URafSessionSubsystem::SetStatus(const FText& NewStatus)
{
	if (!StatusText.EqualTo(NewStatus))
	{
		StatusText = NewStatus;
		OnStatusChanged.Broadcast();
	}
}

void URafSessionSubsystem::StartDestroy()
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	if (!Sessions)
	{
		HandleDestroySessionComplete(NAME_GameSession, false);
		return;
	}

	SetState(ERafSessionState::Destroying);

	if (!Sessions->DestroySession(NAME_GameSession, FOnDestroySessionCompleteDelegate::CreateUObject(this, &URafSessionSubsystem::HandleDestroySessionComplete))
		&& State == ERafSessionState::Destroying)
	{
		// the subsystem refused without reporting it through the delegate
		HandleDestroySessionComplete(NAME_GameSession, false);
	}
}

void URafSessionSubsystem::HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
	RafSessionPrivate::Report(!bWasSuccessful, bWasSuccessful ? TEXT("Left the session.") : TEXT("Couldn't leave the session cleanly."));
	SetState(ERafSessionState::Idle);

	if (JoinAfterDestroy.IsSet())
	{
		const FOnlineSessionSearchResult SearchResult = JoinAfterDestroy.GetValue();
		JoinAfterDestroy.Reset();
		StartJoin(SearchResult);
	}
	else if (bHostAfterDestroy)
	{
		bHostAfterDestroy = false;
		StartCreate();
	}
}

void URafSessionSubsystem::StartCreate()
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	const FUniqueNetIdRepl UserId = GetLocalUserId();
	if (!Sessions || !UserId.IsValid())
	{
		RafSessionPrivate::Report(true, TEXT("Can't host: there's no online subsystem or no signed-in local player."));
		SetStatus(NSLOCTEXT("RafOnline", "HostFailed", "Couldn't create the game."));
		return;
	}

	const URafOnlineSettings* Settings = GetDefault<URafOnlineSettings>();
	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetGameInstance()->GetWorld());

	FOnlineSessionSettings SessionSettings;
	SessionSettings.NumPublicConnections = Settings->MaxPlayers > 0 ? Settings->MaxPlayers : RafSessionPrivate::SteamMaxLobbyMembers;
	// the Null subsystem only supports LAN sessions, and a LAN session on Steam would be a private lobby
	SessionSettings.bIsLANMatch = OnlineSubsystem && OnlineSubsystem->GetSubsystemName() == NULL_SUBSYSTEM;
	// Steam makes the lobby private unless it's advertised
	SessionSettings.bShouldAdvertise = true;
	// otherwise Steam marks the lobby unjoinable after the first member change
	SessionSettings.bAllowJoinInProgress = true;
	// a presence session is a Steam lobby, and Steam requires these two to match
	SessionSettings.bUsesPresence = true;
	SessionSettings.bUseLobbiesIfAvailable = true;
	// a friends-only lobby: friends get "Join Game", and invites work
	SessionSettings.bAllowJoinViaPresence = true;
	SessionSettings.bAllowJoinViaPresenceFriendsOnly = true;
	SessionSettings.bAllowInvites = true;

	SetState(ERafSessionState::Creating);
	SetStatus(NSLOCTEXT("RafOnline", "Creating", "Creating game..."));

	// bound before the call, which can complete synchronously
	CreateCompleteHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
		FOnCreateSessionCompleteDelegate::CreateUObject(this, &URafSessionSubsystem::HandleCreateSessionComplete));

	if (!Sessions->CreateSession(*UserId, NAME_GameSession, SessionSettings) && State == ERafSessionState::Creating)
	{
		// the subsystem refused without reporting it through the delegate
		HandleCreateSessionComplete(NAME_GameSession, false);
	}
}

void URafSessionSubsystem::HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
	if (SessionName != NAME_GameSession)
	{
		return;
	}

	const IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions)
	{
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateCompleteHandle);
	}

	if (!bWasSuccessful)
	{
		RafSessionPrivate::Report(true, TEXT("Couldn't create the session."));
		SetState(ERafSessionState::Idle);
		SetStatus(NSLOCTEXT("RafOnline", "HostFailed", "Couldn't create the game."));
		return;
	}

	const URafOnlineSettings* Settings = GetDefault<URafOnlineSettings>();
	const FNamedOnlineSession* Session = Sessions ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;

	// on Steam the session ID is the lobby ID, which "+connect_lobby <ID>" takes
	RafSessionPrivate::Report(false, FString::Printf(TEXT("Hosting session %s. Opening %s as a listen server, world '%s'."),
		Session ? *Session->GetSessionIdStr() : TEXT("?"), *HostMapPackage, *HostWorldId));

	SetState(ERafSessionState::Travelling);
	SetStatus(FText::GetEmpty());

	// MaxPlayers also sets the game session's cap, which is 16 by default; 0 means no cap. The world save opens the
	// World option's world: the new one for Host, or the one picked under Load
	UGameplayStatics::OpenLevel(GetGameInstance(), FName(*HostMapPackage), true,
		FString::Printf(TEXT("listen?MaxPlayers=%d?%s=%s"), Settings->MaxPlayers, URafSaveSubsystem::WorldOption, *HostWorldId));
}

void URafSessionSubsystem::StartJoin(const FOnlineSessionSearchResult& SearchResult)
{
	const IOnlineSessionPtr Sessions = GetSessionInterface();
	const FUniqueNetIdRepl UserId = GetLocalUserId();
	if (!Sessions || !UserId.IsValid())
	{
		RafSessionPrivate::Report(true, TEXT("Can't join: there's no online subsystem or no signed-in local player."));
		SetStatus(NSLOCTEXT("RafOnline", "JoinFailed", "Couldn't join the game."));
		return;
	}

	SetState(ERafSessionState::Joining);
	SetStatus(NSLOCTEXT("RafOnline", "Joining", "Joining game..."));

	// bound before the call, which can complete synchronously
	JoinCompleteHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
		FOnJoinSessionCompleteDelegate::CreateUObject(this, &URafSessionSubsystem::HandleJoinSessionComplete));

	if (!Sessions->JoinSession(*UserId, NAME_GameSession, SearchResult) && State == ERafSessionState::Joining)
	{
		// the subsystem refused without reporting it through the delegate
		HandleJoinSessionComplete(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
	}
}

void URafSessionSubsystem::HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
	if (SessionName != NAME_GameSession)
	{
		return;
	}

	const IOnlineSessionPtr Sessions = GetSessionInterface();
	if (Sessions)
	{
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinCompleteHandle);
	}

	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		RafSessionPrivate::Report(true, FString::Printf(TEXT("Couldn't join the session: %s."), LexToString(Result)));
		SetState(ERafSessionState::Idle);
		SetStatus(RafSessionPrivate::GetJoinFailureText(Result));

		// don't stay in a lobby whose game this player never reached
		if (HasSession())
		{
			StartDestroy();
		}
		return;
	}

	FString ConnectString;
	if (Sessions)
	{
		Sessions->GetResolvedConnectString(NAME_GameSession, ConnectString);
	}
	RafSessionPrivate::Report(false, FString::Printf(TEXT("Joined the session. Connecting to %s."), *ConnectString));

	UGameInstance* GameInstance = GetGameInstance();
	const ULocalPlayer* LocalPlayer = GameInstance->GetFirstGamePlayer();

	SetState(ERafSessionState::Travelling);
	if (!LocalPlayer || !GameInstance->ClientTravelToSession(LocalPlayer->GetControllerId(), NAME_GameSession))
	{
		RafSessionPrivate::Report(true, TEXT("Couldn't travel to the session: no connect string or no local player controller."));
		SetState(ERafSessionState::Idle);
		SetStatus(NSLOCTEXT("RafOnline", "JoinFailed", "Couldn't join the game."));
		StartDestroy();
	}
}

void URafSessionSubsystem::HandleSessionUserInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult)
{
	// Steam can report success with an empty result, usually because the host runs a different build
	if (!bWasSuccessful || !InviteResult.IsValid())
	{
		RafSessionPrivate::Report(true, TEXT("Couldn't read the game to join. A different build on the host is the usual cause."));
		SetStatus(NSLOCTEXT("RafOnline", "JoinFailed", "Couldn't join the game."));
		return;
	}

	if (State == ERafSessionState::Creating || State == ERafSessionState::Joining || State == ERafSessionState::Travelling)
	{
		RafSessionPrivate::Report(true, FString::Printf(TEXT("Ignoring the request to join %s's game: already creating, joining or loading a game."), *InviteResult.Session.OwningUserName));
		return;
	}

	RafSessionPrivate::Report(false, FString::Printf(TEXT("Joining %s's game (session %s)."), *InviteResult.Session.OwningUserName, *InviteResult.GetSessionIdStr()));

	bHostAfterDestroy = false;

	// a second game session can't be joined, so leave the current one first
	if (State == ERafSessionState::Destroying || HasSession())
	{
		JoinAfterDestroy = InviteResult;
		SetStatus(NSLOCTEXT("RafOnline", "Joining", "Joining game..."));
		if (State != ERafSessionState::Destroying)
		{
			StartDestroy();
		}
		return;
	}

	StartJoin(InviteResult);
}

void URafSessionSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	if (State == ERafSessionState::Travelling)
	{
		SetState(ERafSessionState::Idle);
	}

	// back on the menu with the reason it shows, or arrived somewhere new
	bReturningToMenu = false;

	const IOnlineSessionPtr Sessions = GetSessionInterface();

	// Steam holds the invite that started the game until a handler is bound, and by now there's a player controller to travel with
	if (Sessions && !InviteSessionInterface.IsValid())
	{
		InviteAcceptedHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(
			FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &URafSessionSubsystem::HandleSessionUserInviteAccepted));
		InviteSessionInterface = Sessions;
	}

	if (LoadedWorld->GetNetMode() != NM_Standalone)
	{
		// arrived in a game, as host or client
		SetStatus(FText::GetEmpty());
	}
	else if (State == ERafSessionState::Idle && HasSession())
	{
		// Back on the menu, or a host that couldn't listen. Leaving the Steam lobby stops friends from joining a game that's gone,
		// since Steam hands the lobby to another member when the host leaves.
		RafSessionPrivate::Report(false, TEXT("Leaving the session, since this world isn't networked."));
		StartDestroy();
	}
}

void URafSessionSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString)
{
	if (!IsOwnWorld(World))
	{
		return;
	}

	// a guest's connection failing doesn't end the host's game
	if (NetDriver && NetDriver->IsServer() && !RafSessionPrivate::IsNetDriverFailure(FailureType))
	{
		UE_LOG(LogRaf, Log, TEXT("Online: a guest's connection failed (%s): %s"), ENetworkFailure::ToString(FailureType), *ErrorString);
		return;
	}

	RafSessionPrivate::Report(true, FString::Printf(TEXT("Network failure (%s): %s"), ENetworkFailure::ToString(FailureType), *ErrorString));

	// a guest whose host left can lose the connection before the menu loads, and "Host has left the game." says more
	if (bReturningToMenu)
	{
		return;
	}

	const IOnlineSessionPtr Sessions = GetSessionInterface();
	const FNamedOnlineSession* Session = Sessions ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
	const bool bHosting = Session && Session->bHosting;

	switch (FailureType)
	{
	case ENetworkFailure::NetDriverAlreadyExists:
	case ENetworkFailure::NetDriverCreateFailure:
	case ENetworkFailure::NetDriverListenFailure:
		SetStatus(bHosting
			? NSLOCTEXT("RafOnline", "ListenFailed", "Couldn't start hosting.")
			: NSLOCTEXT("RafOnline", "ConnectFailed", "Couldn't connect to the host."));
		break;
	case ENetworkFailure::PendingConnectionFailure:
		SetStatus(NSLOCTEXT("RafOnline", "ConnectFailed", "Couldn't connect to the host."));
		break;
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
		SetStatus(NSLOCTEXT("RafOnline", "VersionMismatch", "You and the host run different versions of the game."));
		break;
	default:
		SetStatus(NSLOCTEXT("RafOnline", "ConnectionLost", "Lost connection to the host."));
		break;
	}

	// the engine loads the default map next, and HandlePostLoadMap leaves the session there
	if (State == ERafSessionState::Travelling)
	{
		SetState(ERafSessionState::Idle);
	}
}

void URafSessionSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString)
{
	if (!IsOwnWorld(World))
	{
		return;
	}

	RafSessionPrivate::Report(true, FString::Printf(TEXT("Travel failure (%s): %s"), ETravelFailure::ToString(FailureType), *ErrorString));

	const bool bConnecting = FailureType == ETravelFailure::PendingNetGameCreateFailure || FailureType == ETravelFailure::ClientTravelFailure;
	SetStatus(bConnecting
		? NSLOCTEXT("RafOnline", "ConnectFailed", "Couldn't connect to the host.")
		: NSLOCTEXT("RafOnline", "LoadFailed", "Couldn't load the game."));

	// the engine loads the default map next, and HandlePostLoadMap leaves the session there
	if (State == ERafSessionState::Travelling)
	{
		SetState(ERafSessionState::Idle);
	}
}
