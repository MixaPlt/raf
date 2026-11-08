// Development tools for the inventory: an on-screen readout and console commands that drive the same
// requests the inventory UI will use. None of this exists in shipping builds.

#include "RafInventoryComponent.h"
#include "RafInventoryUserComponent.h"
#include "RafItemDefinition.h"
#include "RafItemDrop.h"
#include "RafInteractorComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/OutputDevice.h"
#include "UObject/UObjectIterator.h"
#include "Raf.h"

#if !UE_BUILD_SHIPPING

namespace RafInventoryDebug
{
	TAutoConsoleVariable<bool> CVarDebugInventory(
		TEXT("raf.Inventory.Debug"),
		false,
		TEXT("Lists the local player's inventories and open container on that player's screen, and labels every item drop."));

	/** Returns the local player's pawn in World */
	APawn* FindLocalPawn(UWorld* World)
	{
		APlayerController* const PlayerController = (World && GEngine) ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		return PlayerController ? PlayerController->GetPawn() : nullptr;
	}

	/** Returns the inventory user on the pawn of World's first local player */
	URafInventoryUserComponent* FindLocalUser(UWorld* World)
	{
		const APawn* const Pawn = FindLocalPawn(World);
		return Pawn ? Pawn->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
	}

	/** Returns "[host]" or "[client]", so the log shows which PIE window ran a command */
	const TCHAR* MachineTag(const UWorld* World)
	{
		return (World && World->GetNetMode() == NM_Client) ? TEXT("[client]") : TEXT("[host]");
	}

	/** Finds one of the user's own inventories by component name, such as "Inventory" or "Hotbar", or "container" for the open one */
	URafInventoryComponent* FindInventory(const URafInventoryUserComponent& User, const FString& Name)
	{
		if (Name.Equals(TEXT("container"), ESearchCase::IgnoreCase))
		{
			return User.GetOpenContainer();
		}

		TArray<URafInventoryComponent*> OwnInventories;
		User.GetOwnInventories(OwnInventories);

		for (URafInventoryComponent* const Inventory : OwnInventories)
		{
			if (Inventory->GetName().Equals(Name, ESearchCase::IgnoreCase))
			{
				return Inventory;
			}
		}

		return nullptr;
	}

	/** Returns the names the commands accept, for error messages */
	FString GetInventoryNames(const URafInventoryUserComponent& User)
	{
		TArray<URafInventoryComponent*> OwnInventories;
		User.GetOwnInventories(OwnInventories);

		TArray<FString> Names;
		for (const URafInventoryComponent* const Inventory : OwnInventories)
		{
			Names.Add(Inventory->GetName());
		}

		Names.Add(TEXT("container"));
		return FString::Join(Names, TEXT(", "));
	}

	/** Describes an inventory in a few lines: a header, then one line per filled slot */
	void DescribeInventory(const URafInventoryComponent& Inventory, TArray<FString>& OutLines)
	{
		int32 UsedSlots = 0;
		for (const FRafItemStack& Slot : Inventory.GetSlots())
		{
			UsedSlots += Slot.IsEmpty() ? 0 : 1;
		}

		OutLines.Add(FString::Printf(TEXT("%s ('%s' on %s): %d of %d slots used"),
			*Inventory.GetDisplayName().ToString(), *Inventory.GetName(), *GetNameSafe(Inventory.GetOwner()), UsedSlots, Inventory.GetSlotCount()));

		if (Inventory.GetSlotCount() == 0)
		{
			OutLines.Add(TEXT("    (no slots here yet: they haven't replicated, or this machine never receives them)"));
		}

		for (int32 SlotIndex = 0; SlotIndex < Inventory.GetSlotCount(); ++SlotIndex)
		{
			const FRafItemStack Slot = Inventory.GetSlot(SlotIndex);
			if (!Slot.IsEmpty())
			{
				OutLines.Add(FString::Printf(TEXT("    %d: %s"), SlotIndex, *Slot.ToString()));
			}
		}
	}

	/** Describes everything the user can reach: own inventories, then the open container */
	void DescribeUser(const URafInventoryUserComponent& User, TArray<FString>& OutLines)
	{
		TArray<URafInventoryComponent*> OwnInventories;
		User.GetOwnInventories(OwnInventories);

		for (const URafInventoryComponent* const Inventory : OwnInventories)
		{
			DescribeInventory(*Inventory, OutLines);
		}

		if (const URafInventoryComponent* const Container = User.GetOpenContainer())
		{
			OutLines.Add(TEXT("Open container:"));
			DescribeInventory(*Container, OutLines);
		}
		else
		{
			OutLines.Add(TEXT("No container open"));
		}
	}

	/** Returns "host" or "client" plus the player's name, so log lines from several PIE windows can be told apart */
	FString DescribeMachine(const UWorld* World, const URafInventoryUserComponent& User)
	{
		const APawn* const Pawn = Cast<APawn>(User.GetOwner());
		const APlayerState* const PlayerState = Pawn ? Pawn->GetPlayerState() : nullptr;
		const TCHAR* const Machine = (World && World->GetNetMode() == NM_Client) ? TEXT("client") : TEXT("host");
		return FString::Printf(TEXT("%s, player '%s'"), Machine, PlayerState ? *PlayerState->GetPlayerName() : TEXT("?"));
	}

	/** Draws the readout for the HUD's player, so each PIE window shows its own player's inventories */
	void DrawHUD(AHUD* HUD, UCanvas* Canvas)
	{
		if (!CVarDebugInventory.GetValueOnGameThread() || !HUD || !Canvas || !GEngine)
		{
			return;
		}

		const APlayerController* const PlayerController = HUD->GetOwningPlayerController();
		const APawn* const Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
		const URafInventoryUserComponent* const User = Pawn ? Pawn->FindComponentByClass<URafInventoryUserComponent>() : nullptr;

		TArray<FString> Lines;
		Lines.Add(TEXT("Inventory (raf.Inventory.Debug)"));
		if (User)
		{
			DescribeUser(*User, Lines);
		}
		else
		{
			Lines.Add(TEXT("No pawn with an inventory user"));
		}

		UFont* const Font = GEngine->GetSmallFont();
		const float LineHeight = Font ? Font->GetMaxCharHeight() + 2.0f : 14.0f;
		float Y = 120.0f;

		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			Canvas->SetDrawColor(LineIndex == 0 ? FColor::Yellow : FColor::White);
			Canvas->DrawText(Font, Lines[LineIndex], 40.0f, Y);
			Y += LineHeight;
		}

		// a label over each drop in this player's world. The canvas passed in is the debug canvas, which has no view
		// to project with, so AHUD::Project does that with the HUD's own canvas; with one player per window, both
		// canvases cover the same area
		UWorld* const World = HUD->GetWorld();
		if (!World)
		{
			return;
		}

		Canvas->SetDrawColor(FColor::Cyan);
		for (TActorIterator<ARafItemDrop> It(World); It; ++It)
		{
			const FVector ScreenLocation = HUD->Project(It->GetActorLocation() + FVector(0.0f, 0.0f, 25.0f));
			if (ScreenLocation.Z <= 0.0f)
			{
				// behind the camera
				continue;
			}

			const FString Label = It->GetItem().ToString();
			float TextWidth = 0.0f;
			float TextHeight = 0.0f;
			Canvas->StrLen(Font, Label, TextWidth, TextHeight);
			Canvas->DrawText(Font, Label, ScreenLocation.X - TextWidth * 0.5f, ScreenLocation.Y - TextHeight);
		}
	}

	/** HUDs only exist once the engine runs, so hook into them then */
	FDelayedAutoRegisterHelper RegisterHUDDrawing(EDelayedRegisterRunPhase::EndOfEngineInit, []()
	{
		AHUD::OnHUDPostRender.AddStatic(&DrawHUD);
	});

	/** Loads an item definition by asset name, such as "DA_Rope" */
	URafItemDefinition* LoadItem(const FString& Name)
	{
		if (UAssetManager* const AssetManager = UAssetManager::GetIfInitialized())
		{
			const FSoftObjectPath Path = AssetManager->GetPrimaryAssetPath(FPrimaryAssetId(URafItemDefinition::PrimaryAssetType, FName(*Name)));
			if (URafItemDefinition* const Item = Cast<URafItemDefinition>(Path.TryLoad()))
			{
				return Item;
			}
		}

		// the Asset Manager only knows items in /Game/Inventory/Items, and only after it scanned them
		return LoadObject<URafItemDefinition>(nullptr, *FString::Printf(TEXT("/Game/Inventory/Items/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn);
	}

	void List(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const URafInventoryUserComponent* const User = FindLocalUser(World);
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.List: no local pawn with an inventory user"), MachineTag(World));
			return;
		}

		TArray<FString> Lines;
		DescribeUser(*User, Lines);

		// to the log as well, so results from every PIE window end up in one place
		UE_LOG(LogRaf, Display, TEXT("Inventories of %s:"), *DescribeMachine(World, *User));
		for (const FString& Line : Lines)
		{
			UE_LOG(LogRaf, Display, TEXT("  %s"), *Line);
		}
	}

	void ListAll(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World)
		{
			return;
		}

		// every inventory this machine has, so a client shows what it received of other players' inventories
		const APawn* const LocalPawn = FindLocalPawn(World);
		UE_LOG(LogRaf, Display, TEXT("%s Every inventory on this machine:"), MachineTag(World));

		for (TObjectIterator<URafInventoryComponent> It; It; ++It)
		{
			const URafInventoryComponent* const Inventory = *It;
			if (!Inventory || Inventory->IsTemplate() || Inventory->GetWorld() != World)
			{
				continue;
			}

			TArray<FString> Lines;
			DescribeInventory(*Inventory, Lines);

			const TCHAR* const Whose = (LocalPawn && Inventory->GetOwner() == LocalPawn) ? TEXT("yours") : TEXT("not yours");
			const TCHAR* const Replication = Inventory->bReplicateToOwnerOnly ? TEXT("owner only") : TEXT("everyone");
			for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
			{
				if (LineIndex == 0)
				{
					UE_LOG(LogRaf, Display, TEXT("  [%s, replicates to %s] %s"), Whose, Replication, *Lines[LineIndex]);
				}
				else
				{
					UE_LOG(LogRaf, Display, TEXT("  %s"), *Lines[LineIndex]);
				}
			}
		}
	}

	void Move(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		if (Args.Num() < 4)
		{
			Ar.Logf(TEXT("%s Usage: raf.Inventory.Move <from> <slot> <to> <slot> [count]"), Tag);
			return;
		}

		URafInventoryUserComponent* const User = FindLocalUser(World);
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Move: no local pawn with an inventory user"), Tag);
			return;
		}

		URafInventoryComponent* const From = FindInventory(*User, Args[0]);
		URafInventoryComponent* const To = FindInventory(*User, Args[2]);
		if (!From || !To)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Move: unknown inventory or no container open. Use one of: %s"), Tag, *GetInventoryNames(*User));
			return;
		}

		const int32 FromSlot = FCString::Atoi(*Args[1]);
		const int32 ToSlot = FCString::Atoi(*Args[3]);
		const FRafItemStack Source = From->GetSlot(FromSlot);
		if (Source.IsEmpty())
		{
			Ar.Logf(TEXT("%s raf.Inventory.Move: slot %d of '%s' looks empty here, so nothing was sent"), Tag, FromSlot, *From->GetName());
			return;
		}

		// counts aren't checked here, so bad ones reach the server's validation
		const int32 Count = Args.Num() > 4 ? FCString::Atoi(*Args[4]) : Source.Count;
		User->RequestMoveItem(From, FromSlot, To, ToSlot, Count);
		Ar.Logf(TEXT("%s Asked the server to move %d of %s from '%s' slot %d to '%s' slot %d"),
			Tag, Count, *Source.ToString(), *From->GetName(), FromSlot, *To->GetName(), ToSlot);
	}

	void QuickMove(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		if (Args.Num() < 2)
		{
			Ar.Logf(TEXT("%s Usage: raf.Inventory.QuickMove <from> <slot>"), Tag);
			return;
		}

		URafInventoryUserComponent* const User = FindLocalUser(World);
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.QuickMove: no local pawn with an inventory user"), Tag);
			return;
		}

		URafInventoryComponent* const From = FindInventory(*User, Args[0]);
		if (!From)
		{
			Ar.Logf(TEXT("%s raf.Inventory.QuickMove: unknown inventory or no container open. Use one of: %s"), Tag, *GetInventoryNames(*User));
			return;
		}

		const int32 FromSlot = FCString::Atoi(*Args[1]);
		const FRafItemStack Source = From->GetSlot(FromSlot);
		if (Source.IsEmpty())
		{
			Ar.Logf(TEXT("%s raf.Inventory.QuickMove: slot %d of '%s' looks empty here, so nothing was sent"), Tag, FromSlot, *From->GetName());
			return;
		}

		User->RequestQuickMoveItem(From, FromSlot);
		Ar.Logf(TEXT("%s Asked the server to quick move '%s' slot %d (%s)"), Tag, *From->GetName(), FromSlot, *Source.ToString());
	}

	void Drop(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		if (Args.Num() < 2)
		{
			Ar.Logf(TEXT("%s Usage: raf.Inventory.Drop <from> <slot> [count]"), Tag);
			return;
		}

		URafInventoryUserComponent* const User = FindLocalUser(World);
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Drop: no local pawn with an inventory user"), Tag);
			return;
		}

		URafInventoryComponent* const From = FindInventory(*User, Args[0]);
		if (!From)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Drop: unknown inventory or no container open. Use one of: %s"), Tag, *GetInventoryNames(*User));
			return;
		}

		const int32 FromSlot = FCString::Atoi(*Args[1]);
		const FRafItemStack Source = From->GetSlot(FromSlot);
		if (Source.IsEmpty())
		{
			Ar.Logf(TEXT("%s raf.Inventory.Drop: slot %d of '%s' looks empty here, so nothing was sent"), Tag, FromSlot, *From->GetName());
			return;
		}

		// counts aren't checked here, so bad ones reach the server's validation
		const int32 Count = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : Source.Count;
		User->RequestDropItem(From, FromSlot, Count);
		Ar.Logf(TEXT("%s Asked the server to drop %d of %s from '%s' slot %d"), Tag, Count, *Source.ToString(), *From->GetName(), FromSlot);
	}

	void ListDrops(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World)
		{
			return;
		}

		// every machine has its own copy of each drop, so running this in each window shows what replicated where
		TArray<FString> Lines;
		for (TActorIterator<ARafItemDrop> It(World); It; ++It)
		{
			UPrimitiveComponent* const Mesh = It->GetMesh();
			const bool bAwake = Mesh && Mesh->IsAnyRigidBodyAwake();
			Lines.Add(FString::Printf(TEXT("%s: %s at %s, %s"), *It->GetName(), *It->GetItem().ToString(),
				*It->GetActorLocation().ToCompactString(), bAwake ? TEXT("moving") : TEXT("at rest")));
		}

		UE_LOG(LogRaf, Display, TEXT("%s Drops on this machine: %d"), MachineTag(World), Lines.Num());
		for (const FString& Line : Lines)
		{
			UE_LOG(LogRaf, Display, TEXT("  %s"), *Line);
		}
	}

	void PickUpNearest(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		APlayerController* const PlayerController = (World && GEngine) ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
		const APawn* const Pawn = PlayerController ? PlayerController->GetPawn() : nullptr;
		URafInteractorComponent* const Interactor = Pawn ? Pawn->FindComponentByClass<URafInteractorComponent>() : nullptr;
		if (!Interactor)
		{
			Ar.Logf(TEXT("%s raf.Inventory.PickUpNearest: no local pawn with an interactor"), Tag);
			return;
		}

		const FVector EyeLocation = Pawn->GetPawnViewLocation();
		const ARafItemDrop* Nearest = nullptr;
		double NearestDistanceSquared = FMath::Square(static_cast<double>(Interactor->InteractionDistance));
		for (TActorIterator<ARafItemDrop> It(World); It; ++It)
		{
			const double DistanceSquared = FVector::DistSquared(EyeLocation, It->GetActorLocation());
			if (DistanceSquared < NearestDistanceSquared)
			{
				NearestDistanceSquared = DistanceSquared;
				Nearest = *It;
			}
		}

		if (!Nearest)
		{
			Ar.Logf(TEXT("%s raf.Inventory.PickUpNearest: no drop within %.0f cm"), Tag, Interactor->InteractionDistance);
			return;
		}

		// look at it so the interactor's own trace focuses it, then press Interact, so the pickup goes through the real
		// path: focus, prompt, server RPC, reach and room checks. The view takes a frame or more to turn, so check
		// every PickUpCheckInterval until the trace focuses the drop, and give up after PickUpMaxChecks
		constexpr float PickUpCheckInterval = 0.05f;
		constexpr int32 PickUpMaxChecks = 40;

		PlayerController->SetControlRotation((Nearest->GetActorLocation() - EyeLocation).Rotation());

		const TSharedRef<FTimerHandle> TimerHandle = MakeShared<FTimerHandle>();
		const TSharedRef<int32> ChecksLeft = MakeShared<int32>(PickUpMaxChecks);
		const TWeakObjectPtr<UWorld> WeakWorld = World;
		const TWeakObjectPtr<URafInteractorComponent> WeakInteractor = Interactor;
		const TWeakObjectPtr<const ARafItemDrop> WeakDrop = Nearest;
		const FString MachineName = Tag;

		World->GetTimerManager().SetTimer(*TimerHandle, FTimerDelegate::CreateLambda([TimerHandle, ChecksLeft, WeakWorld, WeakInteractor, WeakDrop, MachineName]()
		{
			URafInteractorComponent* const PressingInteractor = WeakInteractor.Get();
			const ARafItemDrop* const TargetDrop = WeakDrop.Get();
			const FRafInteractionFocus Focus = PressingInteractor ? PressingInteractor->GetFocus() : FRafInteractionFocus();
			const bool bFocused = TargetDrop && Focus.Interactable == TargetDrop;

			if (bFocused)
			{
				// Interact sends nothing while the prompt is greyed out, for example with no room
				UE_LOG(LogRaf, Display, TEXT("%s raf.Inventory.PickUpNearest: pressing Interact on %s, prompt '%s', %s"), *MachineName,
					*TargetDrop->GetName(), *Focus.Prompt.ActionText.ToString(), Focus.bCanInteract ? TEXT("usable") : TEXT("greyed out"));
				PressingInteractor->Interact();
			}

			--(*ChecksLeft);
			const bool bGiveUp = !PressingInteractor || !TargetDrop || *ChecksLeft <= 0;
			if (!bFocused && bGiveUp)
			{
				UE_LOG(LogRaf, Display, TEXT("%s raf.Inventory.PickUpNearest gave up: the interaction trace focuses '%s', not the drop"),
					*MachineName, *GetNameSafe(Focus.Interactable));
			}

			if (bFocused || bGiveUp)
			{
				if (UWorld* const TimerWorld = WeakWorld.Get())
				{
					TimerWorld->GetTimerManager().ClearTimer(*TimerHandle);
				}
			}
		}), PickUpCheckInterval, true);

		Ar.Logf(TEXT("%s Looking at %s (%s) and pressing Interact once it's focused"), Tag, *Nearest->GetName(), *Nearest->GetItem().ToString());
	}

	void Close(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		URafInventoryUserComponent* const User = FindLocalUser(World);
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Close: no local pawn with an inventory user"), Tag);
			return;
		}

		if (!User->GetOpenContainer())
		{
			Ar.Logf(TEXT("%s raf.Inventory.Close: no container is open"), Tag);
			return;
		}

		User->RequestCloseContainer();
		Ar.Logf(TEXT("%s Asked the server to close the open container"), Tag);
	}

	void Give(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const TCHAR* const Tag = MachineTag(World);
		if (Args.Num() < 1)
		{
			Ar.Logf(TEXT("%s Usage: raf.Inventory.Give <item asset name> [count] [player index, 0 = host]"), Tag);
			return;
		}

		if (!World || World->GetNetMode() == NM_Client)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Give changes inventories directly, so it only runs on the host. Use it in the host's window."), Tag);
			return;
		}

		URafItemDefinition* const Item = LoadItem(Args[0]);
		if (!Item)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Give: no item named '%s' in /Game/Inventory/Items"), Tag, *Args[0]);
			return;
		}

		const int32 Count = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 1;
		const int32 PlayerIndex = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 0;

		// players in the order they joined; the host comes first
		const AGameStateBase* const GameState = World->GetGameState();
		const APlayerState* const PlayerState = (GameState && GameState->PlayerArray.IsValidIndex(PlayerIndex)) ? GameState->PlayerArray[PlayerIndex].Get() : nullptr;
		const APawn* const Pawn = PlayerState ? PlayerState->GetPawn() : nullptr;
		URafInventoryUserComponent* const User = Pawn ? Pawn->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
		if (!User)
		{
			Ar.Logf(TEXT("%s raf.Inventory.Give: player %d has no pawn with an inventory user"), Tag, PlayerIndex);
			return;
		}

		const int32 Added = User->AddToOwnInventories(Item, Count);
		UE_LOG(LogRaf, Display, TEXT("raf.Inventory.Give: gave %d of %d %s to player %d ('%s')"),
			Added, Count, *Item->GetDisplayName().ToString(), PlayerIndex, *PlayerState->GetPlayerName());
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListCommand(
		TEXT("raf.Inventory.List"),
		TEXT("Logs the local player's inventories and open container to LogRaf."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&List));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListAllCommand(
		TEXT("raf.Inventory.ListAll"),
		TEXT("Logs every inventory this machine has to LogRaf, including other players'. On a client, other players' inventories should show no slots."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListAll));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice MoveCommand(
		TEXT("raf.Inventory.Move"),
		TEXT("raf.Inventory.Move <from> <slot> <to> <slot> [count]: asks the server to move items for the local player. From and to are inventory component names (Inventory, Hotbar) or 'container'. Count defaults to the whole stack."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Move));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice QuickMoveCommand(
		TEXT("raf.Inventory.QuickMove"),
		TEXT("raf.Inventory.QuickMove <from> <slot>: asks the server to move a whole slot to the other side (own inventories <-> open container, or between own inventories)."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&QuickMove));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice DropCommand(
		TEXT("raf.Inventory.Drop"),
		TEXT("raf.Inventory.Drop <from> <slot> [count]: asks the server to drop items from the local player's inventory (or 'container') into the world. Count defaults to the whole stack."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Drop));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListDropsCommand(
		TEXT("raf.Inventory.ListDrops"),
		TEXT("Logs every item drop this machine has to LogRaf, with its item, location and whether it's still moving."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListDrops));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice PickUpNearestCommand(
		TEXT("raf.Inventory.PickUpNearest"),
		TEXT("Turns the local player toward the nearest item drop within reach and presses Interact, through the real interaction path."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&PickUpNearest));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CloseCommand(
		TEXT("raf.Inventory.Close"),
		TEXT("Asks the server to close the local player's open container."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Close));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice GiveCommand(
		TEXT("raf.Inventory.Give"),
		TEXT("raf.Inventory.Give <item asset name> [count] [player index]: host only. Adds items to a player's own inventories the way pickups do. Player 0 is the host."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Give));
}

#endif // !UE_BUILD_SHIPPING
