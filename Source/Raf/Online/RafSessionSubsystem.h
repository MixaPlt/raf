#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RafSessionSubsystem.generated.h"

class UNetDriver;

/** What the session subsystem is doing */
enum class ERafSessionState : uint8
{
	/** Nothing in progress */
	Idle,
	/** Leaving the current session before hosting or joining another */
	Destroying,
	/** Creating a session to host */
	Creating,
	/** Joining a friend's session */
	Joining,
	/** Loading the game map, as host or as client */
	Travelling
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FRafSessionStatusChanged);

/**
 *  Hosts and joins games over Steam. Without Steam (and in PIE) it uses the Null online subsystem, which only allows LAN and direct IP connections.
 *
 *  HostGame (a new world) and HostWorld (a saved one) create a friends-only Steam lobby, then open the map as a listen server.
 *  Friends join through the Steam overlay: "Join Game" in the friends list and accepted invites both arrive as an accepted invite,
 *  also when Steam starts the game for one (+connect_lobby on the command line).
 *  When a game ends, the engine loads the default map (the main menu), and this subsystem leaves the Steam lobby.
 *
 *  Lives as long as the game instance, so it survives map changes. Session state is local to each machine and isn't replicated.
 */
UCLASS()
class URafSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:

	/** Starts listening for map loads and network failures */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** Stops listening */
	virtual void Deinitialize() override;

	/** Starts a new world that friends can join: creates a session, then opens the game map as a listen server. Leaves the current session first. */
	UFUNCTION(BlueprintCallable, Category="Online")
	void HostGame();

	/** Hosts a saved world (see URafSaveSubsystem::ListWorlds): creates a session, then opens the world's own map as a listen server. Leaves the current session first. */
	UFUNCTION(BlueprintCallable, Category="Online")
	void HostWorld(const FString& WorldId);

	/**
	 *  Leaves the game for the main menu, where this subsystem leaves the Steam lobby. A host takes everyone along: the engine
	 *  sends each guest back with "Host has left the game." A guest leaves the host's game, which goes on. Ignored while IsBusy.
	 */
	UFUNCTION(BlueprintCallable, Category="Online")
	void LeaveGame();

	/**
	 *  Shows Reason as the status text, empty when the player left on their own, and keeps connection failures from replacing it
	 *  until the menu loads. ARafPlayerController calls it when the server sends the player back to the menu.
	 */
	void SetReturnReason(const FText& Reason);

	/** Returns true while a game is being created, joined, left or loaded */
	UFUNCTION(BlueprintPure, Category="Online")
	bool IsBusy() const;

	/** Returns what the session is doing or why the last game ended, for example "Lost connection to the host." Empty when there's nothing to report. */
	UFUNCTION(BlueprintPure, Category="Online")
	FText GetStatusText() const;

	/** Called when IsBusy or GetStatusText change */
	UPROPERTY(BlueprintAssignable, Category="Online")
	FRafSessionStatusChanged OnStatusChanged;

private:

	/** Returns the session interface of this game instance's online subsystem, or null */
	IOnlineSessionPtr GetSessionInterface() const;

	/** Returns the online ID of the first local player */
	FUniqueNetIdRepl GetLocalUserId() const;

	/** Returns true if this machine has a game session, in any state */
	bool HasSession() const;

	/** Returns true if World belongs to this game instance. Null counts, since failures can arrive between worlds. */
	bool IsOwnWorld(const UWorld* World) const;

	/** Changes State and tells listeners */
	void SetState(ERafSessionState NewState);

	/** Changes the status text and tells listeners */
	void SetStatus(const FText& NewStatus);

	/** Hosts WorldId on MapPackage: creates the session, after leaving the current one */
	void StartHosting(const FString& WorldId, const FString& MapPackage);

	/** Leaves the game session, then continues with a pending host or join */
	void StartDestroy();

	/** Creates the game session for hosting */
	void StartCreate();

	/** Joins the game session in SearchResult */
	void StartJoin(const FOnlineSessionSearchResult& SearchResult);

	/** Continues with a pending host or join */
	void HandleDestroySessionComplete(FName SessionName, bool bWasSuccessful);

	/** Opens the game map as a listen server */
	void HandleCreateSessionComplete(FName SessionName, bool bWasSuccessful);

	/** Travels to the host */
	void HandleJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);

	/** Joins the game a friend invited this player to, or that this player chose with "Join Game" */
	void HandleSessionUserInviteAccepted(const bool bWasSuccessful, const int32 ControllerId, FUniqueNetIdPtr UserId, const FOnlineSessionSearchResult& InviteResult);

	/** Binds the invite handler after the first map load and leaves sessions that outlived their game */
	void HandlePostLoadMap(UWorld* LoadedWorld);

	/** Records why the connection ended. The engine then loads the default map. */
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& ErrorString);

	/** Records why loading the game failed. The engine then loads the default map. */
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& ErrorString);

	/** What the subsystem is doing */
	ERafSessionState State = ERafSessionState::Idle;

	/** What the session is doing or why the last game ended */
	FText StatusText;

	/** Host once the current session is destroyed */
	bool bHostAfterDestroy = false;

	/** World being hosted: the World option the game map opens with */
	FString HostWorldId;

	/** Package of the map being hosted, such as /Game/ThirdPerson/Lvl_ThirdPerson */
	FString HostMapPackage;

	/** Join this session once the current session is destroyed */
	TOptional<FOnlineSessionSearchResult> JoinAfterDestroy;

	/** True from going back to the menu until a map loads, so the dropped connection that follows doesn't replace the reason */
	bool bReturningToMenu = false;

	/** Session interface the invite handler is bound to */
	TWeakPtr<IOnlineSession, ESPMode::ThreadSafe> InviteSessionInterface;

	FDelegateHandle InviteAcceptedHandle;
	FDelegateHandle CreateCompleteHandle;
	FDelegateHandle JoinCompleteHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
};
