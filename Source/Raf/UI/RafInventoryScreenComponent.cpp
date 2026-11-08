#include "RafInventoryScreenComponent.h"
#include "RafInventoryComponent.h"
#include "RafInventoryUserComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace RafInventoryScreenPrivate
{
	TAutoConsoleVariable<bool> CVarDebugUI(
		TEXT("raf.UI.Debug"),
		false,
		TEXT("Prints the local player's inventory screen state on screen whenever it changes."));
}

URafInventoryScreenComponent::URafInventoryScreenComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

URafInventoryScreenComponent* URafInventoryScreenComponent::FindForController(const AController* Controller)
{
	return Controller ? Controller->FindComponentByClass<URafInventoryScreenComponent>() : nullptr;
}

void URafInventoryScreenComponent::Toggle()
{
	if (bIsOpen)
	{
		Close();
	}
	else
	{
		Open();
	}
}

void URafInventoryScreenComponent::Open()
{
	if (!IsLocalPlayerScreen() || bIsOpen)
	{
		return;
	}

	const URafInventoryUserComponent* const User = InventoryUser.Get();
	SetScreenState(true, User ? User->GetOpenContainer() : nullptr);
}

void URafInventoryScreenComponent::Close()
{
	if (!IsLocalPlayerScreen())
	{
		return;
	}

	SetScreenState(false, nullptr);

	// the server keeps the container open for this player until told otherwise
	URafInventoryUserComponent* const User = InventoryUser.Get();
	if (User && User->GetOpenContainer())
	{
		User->RequestCloseContainer();
	}
}

void URafInventoryScreenComponent::BeginPlay()
{
	Super::BeginPlay();

	// the pawn arrives after BeginPlay on clients and changes on respawn, so follow whichever one is possessed
	if (APlayerController* const PlayerController = GetPlayerController())
	{
		PlayerController->OnPossessedPawnChanged.AddUniqueDynamic(this, &URafInventoryScreenComponent::OnPossessedPawnChanged);
		FollowPawn(PlayerController->GetPawn());
	}
}

void URafInventoryScreenComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APlayerController* const PlayerController = GetPlayerController())
	{
		PlayerController->OnPossessedPawnChanged.RemoveDynamic(this, &URafInventoryScreenComponent::OnPossessedPawnChanged);
	}

	FollowPawn(nullptr);

	Super::EndPlay(EndPlayReason);
}

void URafInventoryScreenComponent::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	FollowPawn(NewPawn);
}

void URafInventoryScreenComponent::FollowPawn(APawn* Pawn)
{
	URafInventoryUserComponent* const NewUser = Pawn ? Pawn->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
	if (NewUser == InventoryUser.Get())
	{
		return;
	}

	if (URafInventoryUserComponent* const OldUser = InventoryUser.Get())
	{
		OldUser->OnOpenContainerChanged.RemoveDynamic(this, &URafInventoryScreenComponent::OnOpenContainerChanged);
	}

	InventoryUser = NewUser;

	if (NewUser)
	{
		NewUser->OnOpenContainerChanged.AddUniqueDynamic(this, &URafInventoryScreenComponent::OnOpenContainerChanged);
	}

	// a container belongs to the pawn that opened it, so show the new pawn's (usually none)
	OnOpenContainerChanged(NewUser ? NewUser->GetOpenContainer() : nullptr);
}

void URafInventoryScreenComponent::OnOpenContainerChanged(URafInventoryComponent* Container)
{
	// the inventory user also broadcasts on the server for remote players, who have no screen here
	if (!IsLocalPlayerScreen())
	{
		return;
	}

	if (Container)
	{
		SetScreenState(true, Container);
	}
	else if (bIsOpen)
	{
		// the container closed (out of range, destroyed, or replaced), but the player's own inventory stays up
		SetScreenState(true, nullptr);
	}
}

void URafInventoryScreenComponent::SetScreenState(bool bNewIsOpen, URafInventoryComponent* NewContainer)
{
	if (!bNewIsOpen)
	{
		NewContainer = nullptr;
	}

	if (bIsOpen == bNewIsOpen && CurrentContainer.Get() == NewContainer)
	{
		return;
	}

	bIsOpen = bNewIsOpen;
	CurrentContainer = NewContainer;

	// ARafPlayerController sets the cursor and input mode from this, since the in-game menu shares them
	if (RafInventoryScreenPrivate::CVarDebugUI.GetValueOnGameThread() && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 3.0f, FColor::Cyan, FString::Printf(TEXT("%s inventory screen: %s, container %s"),
			*GetNameSafe(GetOwner()), bIsOpen ? TEXT("open") : TEXT("closed"), *GetNameSafe(NewContainer)));
	}

	OnInventoryScreenChanged.Broadcast(bIsOpen, NewContainer);
}

APlayerController* URafInventoryScreenComponent::GetPlayerController() const
{
	return Cast<APlayerController>(GetOwner());
}

bool URafInventoryScreenComponent::IsLocalPlayerScreen() const
{
	const APlayerController* const PlayerController = GetPlayerController();
	return PlayerController && PlayerController->IsLocalController();
}
