#include "RafSaveSubsystem.h"
#include "RafSaveComponent.h"
#include "RafSaveSettings.h"
#include "RafSaveable.h"
#include "RafWorldSaveGame.h"
#include "RafPlayerController.h"
#include "RafVehicle.h"
#include "RafVehiclePassengerComponent.h"
#include "RafWaterSubsystem.h"
#include "RafWorldGenerator.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/OnlineReplStructs.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Templates/Function.h"
#include "TimerManager.h"
#include "Raf.h"

const TCHAR* URafSaveSubsystem::WorldOption = TEXT("World");
const TCHAR* URafSaveSubsystem::PlayerKeyOption = TEXT("RafPlayerKey");

namespace RafSaveSubsystemPrivate
{
	/** Longest world ID, so folder names stay short */
	constexpr int32 MaxWorldIdLength = 64;

	/** How often held actors check for their ground, in seconds. A few times a second is plenty: terrain takes about a second to build. */
	constexpr float HoldCheckInterval = 0.2f;

	/** Prefix of new worlds' IDs, which are numbered */
	const TCHAR* const NewWorldPrefix = TEXT("World_");

	/** Returns the folder that holds one folder per world */
	FString GetWorldsDirectory()
	{
		return FPaths::ProjectSavedDir() / TEXT("SaveGames") / TEXT("Worlds");
	}

	/** Lists the folder names of the saved worlds */
	TArray<FString> FindWorldFolders()
	{
		TArray<FString> Folders;
		IFileManager::Get().FindFiles(Folders, *(GetWorldsDirectory() / TEXT("*")), false, true);
		return Folders;
	}

	/** Returns the backup that saving keeps of the previous file */
	FString GetBackupPath(const FString& Path)
	{
		return FPaths::ChangeExtension(Path, TEXT("bak"));
	}

	/**
	 *  Writes Bytes to Path without ever leaving a half-written save: to a temporary file first, which then replaces
	 *  the save. The save it replaces becomes the backup. Runs on a worker thread.
	 */
	bool WriteFileSafely(const FString& Path, const TArray<uint8>& Bytes)
	{
		IFileManager& FileManager = IFileManager::Get();
		FileManager.MakeDirectory(*FPaths::GetPath(Path), true);

		const FString TempPath = Path + TEXT(".tmp");
		if (!FFileHelper::SaveArrayToFile(Bytes, *TempPath))
		{
			return false;
		}

		if (FileManager.FileExists(*Path) && !FileManager.Move(*GetBackupPath(Path), *Path, true, true))
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: couldn't keep a backup of %s"), *Path);
		}

		return FileManager.Move(*Path, *TempPath, true, true);
	}

	/** Reads one world save file. Null when it can't be read. */
	URafWorldSaveGame* ReadFile(const FString& Path)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent))
		{
			return nullptr;
		}

		return Cast<URafWorldSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	}

	/** Reads a world's save, or its backup when the save is damaged. bOutFileExists tells a world that was never saved from one that can't be read. */
	URafWorldSaveGame* ReadWorld(const FString& Path, bool& bOutFileExists)
	{
		IFileManager& FileManager = IFileManager::Get();
		const FString BackupPath = GetBackupPath(Path);
		const bool bSaveExists = FileManager.FileExists(*Path);
		const bool bBackupExists = FileManager.FileExists(*BackupPath);
		bOutFileExists = bSaveExists || bBackupExists;

		if (bSaveExists)
		{
			if (URafWorldSaveGame* const Loaded = ReadFile(Path))
			{
				return Loaded;
			}

			UE_LOG(LogRaf, Warning, TEXT("Save: %s can't be read"), *Path);
		}

		if (bBackupExists)
		{
			if (URafWorldSaveGame* const Loaded = ReadFile(BackupPath))
			{
				UE_LOG(LogRaf, Warning, TEXT("Save: loaded the backup %s instead"), *BackupPath);
				return Loaded;
			}
		}

		return nullptr;
	}

	/** Returns the map's package without PIE's prefix, so PIE and packaged games record the same map */
	FString GetMapPackage(const UWorld& World)
	{
		return UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	}

	/** Returns the saved object stored under Key, or null */
	const FRafSavedObject* FindObject(const TArray<FRafSavedObject>& Objects, const FString& Key)
	{
		return Objects.FindByPredicate([&Key](const FRafSavedObject& Each)
		{
			return Each.Key == Key;
		});
	}

	/**
	 *  Returns true for a pawn that a player controls now: those are saved with their player instead. A player's
	 *  character that nobody possesses at the moment, such as one left behind in raf.Debug.Noclip or the host's at the
	 *  closing save, isn't one. Nothing attaches characters yet; whatever first does, such as a seat, should be covered
	 *  here too, or such a character is saved with what it's attached to as well as with its player.
	 */
	bool IsPlayerPawn(const AActor& Actor)
	{
		const APawn* const Pawn = Cast<APawn>(&Actor);
		return Pawn && Pawn->IsPlayerControlled();
	}

	/**
	 *  Calls Visit for every object within Actor whose SaveGame fields the save keeps, with its key: each component
	 *  that has SaveGame fields, by name, then each attached actor without a Raf Save of its own, named after the
	 *  component it's attached to, and its components with that as a prefix (LeftEngine, LeftEngine.Thruster). The
	 *  actor itself isn't visited, since records keep its own fields apart. Attached pawns that a player controls now
	 *  (IsPlayerPawn) are left out, with what's attached to them, since they're saved with their players; other pawns
	 *  are visited like any attached actor. With bWithOwnSaves, attached actors that have a Raf Save of their own are
	 *  visited too, for an actor whose state another object saves (WriteActorState).
	 */
	void ForEachSavedObject(AActor& Actor, const FString& Prefix, TFunctionRef<void(UObject&, const FString&)> Visit, bool bWithOwnSaves = false)
	{
		TInlineComponentArray<UActorComponent*> Components(&Actor);
		for (UActorComponent* const Component : Components)
		{
			if (Component && URafWorldSaveGame::HasSaveGameFields(Component->GetClass()))
			{
				Visit(*Component, Prefix + Component->GetName());
			}
		}

		TArray<AActor*> AttachedActors;
		Actor.GetAttachedActors(AttachedActors, true, false);

		for (AActor* const Attached : AttachedActors)
		{
			// actors with their own Raf Save are saved on their own, unless the whole actor is another's, and pawns a
			// player controls with their players; any other pawn, such as a creature, is saved with what it's attached to
			if (!Attached || (!bWithOwnSaves && Attached->FindComponentByClass<URafSaveComponent>()) || IsPlayerPawn(*Attached))
			{
				continue;
			}

			// named after the mount, which every copy of the vehicle has, like part IDs
			const USceneComponent* const Root = Attached->GetRootComponent();
			const USceneComponent* const Mount = Root ? Root->GetAttachParent() : nullptr;
			const FString Key = Prefix + (Mount ? Mount->GetName() : Attached->GetName());

			if (URafWorldSaveGame::HasSaveGameFields(Attached->GetClass()))
			{
				Visit(*Attached, Key);
			}

			ForEachSavedObject(*Attached, Key + TEXT("."), Visit, bWithOwnSaves);
		}
	}

	/** Writes the SaveGame fields of everything ForEachSavedObject visits */
	void WriteObjects(AActor& Actor, TArray<FRafSavedObject>& OutObjects, bool bWithOwnSaves = false)
	{
		OutObjects.Reset();
		ForEachSavedObject(Actor, FString(), [&OutObjects, &Actor](UObject& Object, const FString& Key)
		{
			if (FindObject(OutObjects, Key))
			{
				UE_LOG(LogRaf, Warning, TEXT("Save: '%s' has two objects saved as '%s', so only the first is kept. Mount each attachment on its own component."),
					*Actor.GetName(), *Key);
				return;
			}

			FRafSavedObject& Saved = OutObjects.AddDefaulted_GetRef();
			Saved.Key = Key;
			URafWorldSaveGame::WriteFields(Object, Saved.Data);
		}, bWithOwnSaves);
	}

	/**
	 *  Restores the SaveGame fields of everything ForEachSavedObject visits, and lists what was restored. Each saved key
	 *  goes to the first object with it, as WriteObjects kept only the first, and a saved key no object has any more is
	 *  logged, since the next save drops it.
	 */
	void ReadObjects(AActor& Actor, const TArray<FRafSavedObject>& Objects, TArray<UObject*>& OutRestored, bool bWithOwnSaves = false)
	{
		TSet<FString> ReadKeys;
		ForEachSavedObject(Actor, FString(), [&Objects, &OutRestored, &ReadKeys](UObject& Object, const FString& Key)
		{
			const FRafSavedObject* const Saved = FindObject(Objects, Key);
			if (Saved && !ReadKeys.Contains(Key))
			{
				ReadKeys.Add(Key);
				URafWorldSaveGame::ReadFields(Object, Saved->Data);
				OutRestored.Add(&Object);
			}
		}, bWithOwnSaves);

		for (const FRafSavedObject& Saved : Objects)
		{
			if (!ReadKeys.Contains(Saved.Key))
			{
				UE_LOG(LogRaf, Warning, TEXT("Save: '%s' has no '%s' any more, so its saved state was dropped."), *Actor.GetName(), *Saved.Key);
			}
		}
	}

	/** Runs the load hooks of everything that was restored */
	void NotifyLoaded(const TArray<UObject*>& Restored)
	{
		for (UObject* const Object : Restored)
		{
			if (IsValid(Object) && Object->Implements<URafSaveable>())
			{
				IRafSaveable::Execute_OnRafLoaded(Object);
			}
		}
	}

	/**
	 *  Broadcasts OnLoaded on the Raf Save of each actor other than Except that anything in Restored belongs to, once
	 *  each, in the order they were restored, after every load hook, as RestoreActor does after a record's
	 */
	void BroadcastLoaded(const TArray<UObject*>& Restored, const AActor& Except)
	{
		TArray<AActor*, TInlineAllocator<8>> Actors;
		for (UObject* const Object : Restored)
		{
			AActor* Owner = Cast<AActor>(Object);
			if (!Owner)
			{
				const UActorComponent* const Component = Cast<UActorComponent>(Object);
				Owner = Component ? Component->GetOwner() : nullptr;
			}
			if (Owner && Owner != &Except)
			{
				Actors.AddUnique(Owner);
			}
		}

		for (AActor* const Actor : Actors)
		{
			// a load hook may have removed it
			URafSaveComponent* const Component = (IsValid(Actor) && !Actor->IsActorBeingDestroyed()) ? Actor->FindComponentByClass<URafSaveComponent>() : nullptr;
			if (Component)
			{
				Component->OnLoaded.Broadcast();
			}
		}
	}

	/** Returns the actor's root when it simulates physics */
	UPrimitiveComponent* GetSimulatingRoot(const AActor& Actor)
	{
		UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Actor.GetRootComponent());
		return (Root && Root->IsSimulatingPhysics()) ? Root : nullptr;
	}

	/**
	 *  A player saved mid-jump aboard comes back in the air, where floor detection finds no base, and would fall in the
	 *  world while the vehicle moves on. Bases them on the vehicle when its floor is below them, so riding keeps them based
	 *  until they land on their spot
	 */
	void KeepRiding(ACharacter& Character, const AActor& VehicleActor)
	{
		const ARafVehicle* const Vehicle = Cast<ARafVehicle>(&VehicleActor);
		UPrimitiveComponent* const Hull = Vehicle ? Vehicle->GetHull() : nullptr;
		UCharacterMovementComponent* const Movement = Character.GetCharacterMovement();
		if (!Hull || !Movement || Character.GetMovementBaseObject())
		{
			return;
		}

		// the same test that kept them based when they were saved: the engine's floor check with the vehicle's height and
		// the capsule's full radius. Any hit counts, walkable or not, as it does there. A blocked spot puts the player at a
		// Player Start instead, where the vehicle's floor isn't below them
		const float Height = Vehicle->GetPassengerStayBasedInAirHeight();
		FFindFloorResult Floor;
		Movement->ComputeFloorDist(Character.GetActorLocation(), Height, Height, Floor, Character.GetCapsuleComponent()->GetScaledCapsuleRadius());

		if (Floor.bBlockingHit && ARafVehicle::FindVehicleOf(Floor.HitResult.GetComponent()) == Vehicle)
		{
			FMovementBaseInterfaceData HullBase(Hull);
			Movement->SetBase(&HullBase);
		}
	}

	/** Copies an actor with a Raf Save into a record */
	void GatherActor(const URafSaveComponent& Component, AActor& Actor, FRafSavedActor& OutRecord)
	{
		OutRecord.Id = Component.GetSaveId();
		if (!OutRecord.Id.IsPlaced())
		{
			OutRecord.Class = FSoftClassPath(Actor.GetClass());
		}

		// an attached actor follows its parent
		if (Component.bSaveTransform && !Actor.GetAttachParentActor())
		{
			OutRecord.bHasTransform = true;
			OutRecord.Transform = Actor.GetActorTransform();

			if (const UPrimitiveComponent* const Root = GetSimulatingRoot(Actor))
			{
				OutRecord.bHasVelocity = true;
				OutRecord.LinearVelocity = Root->GetPhysicsLinearVelocity();
				OutRecord.AngularVelocity = Root->GetPhysicsAngularVelocityInDegrees();
			}
		}

		if (URafWorldSaveGame::HasSaveGameFields(Actor.GetClass()))
		{
			URafWorldSaveGame::WriteFields(Actor, OutRecord.Data);
		}

		WriteObjects(Actor, OutRecord.Objects);
	}
}

void URafSaveSubsystem::WriteActorState(AActor& Actor, TArray<uint8>& OutFields, TArray<FRafSavedObject>& OutObjects)
{
	using namespace RafSaveSubsystemPrivate;

	OutFields.Reset();
	if (URafWorldSaveGame::HasSaveGameFields(Actor.GetClass()))
	{
		URafWorldSaveGame::WriteFields(Actor, OutFields);
	}
	WriteObjects(Actor, OutObjects, true);
}

void URafSaveSubsystem::ReadActorState(AActor& Actor, const TArray<uint8>& Fields, const TArray<FRafSavedObject>& Objects)
{
	using namespace RafSaveSubsystemPrivate;

	// the actor first, then what's in it, and the hooks in the same order, as RestoreActor does
	URafWorldSaveGame::ReadFields(Actor, Fields);
	TArray<UObject*> Restored;
	Restored.Add(&Actor);
	ReadObjects(Actor, Objects, Restored, true);
	NotifyLoaded(Restored);

	// An attached actor with a Raf Save of its own, such as a container, has no record to be restored from: this is its
	// restore, so its OnLoaded comes now, as a record's would. Actor is one the save leaves to another object, so a Raf
	// Save on it is left out, as RegisterSavedByOther leaves out its record
	BroadcastLoaded(Restored, Actor);
}

void URafSaveSubsystem::RegisterSavedByOther(AActor& Actor)
{
	ActorsSavedByOthers.Add(&Actor);
}

void URafSaveSubsystem::UnregisterSavedByOther(AActor& Actor)
{
	ActorsSavedByOthers.Remove(&Actor);
}

bool URafSaveSubsystem::IsSavedByOther(const AActor& Actor) const
{
	for (const AActor* Each = &Actor; Each; Each = Each->GetAttachParentActor())
	{
		if (ActorsSavedByOthers.Contains(const_cast<AActor*>(Each)))
		{
			return true;
		}
	}
	return false;
}

URafSaveSubsystem* URafSaveSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* const World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* const GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<URafSaveSubsystem>() : nullptr;
}

FString URafSaveSubsystem::GetWorldFilePath(const FString& InWorldId)
{
	return RafSaveSubsystemPrivate::GetWorldsDirectory() / InWorldId / TEXT("World.sav");
}

FString URafSaveSubsystem::MakeNewWorldId()
{
	using namespace RafSaveSubsystemPrivate;

	// numbered after the highest one, so a new world never reuses another's number
	int32 Highest = 0;
	for (const FString& Folder : FindWorldFolders())
	{
		const FString Number = Folder.Mid(FCString::Strlen(NewWorldPrefix));
		if (Folder.StartsWith(NewWorldPrefix) && !Number.IsEmpty() && Number.IsNumeric())
		{
			Highest = FMath::Max(Highest, FCString::Atoi(*Number));
		}
	}

	return FString::Printf(TEXT("%s%d"), NewWorldPrefix, Highest + 1);
}

void URafSaveSubsystem::ListWorlds(TArray<FRafWorldInfo>& OutWorlds)
{
	using namespace RafSaveSubsystemPrivate;

	OutWorlds.Reset();

	for (const FString& Folder : FindWorldFolders())
	{
		bool bFileExists = false;
		const URafWorldSaveGame* const Save = ReadWorld(GetWorldFilePath(Folder), bFileExists);

		// PIE's own worlds belong to playing a map directly, not to the menu
		if (!Save || Save->bPIEWorld)
		{
			continue;
		}

		FRafWorldInfo& Info = OutWorlds.AddDefaulted_GetRef();
		Info.WorldId = Folder;
		Info.DisplayName = Save->WorldName.IsEmpty() ? Folder : Save->WorldName;
		Info.MapPackage = Save->MapPackage;
		Info.PlayTime = Save->PlayTime;
		Info.LastSaved = Save->LastSaved;
	}

	OutWorlds.Sort([](const FRafWorldInfo& A, const FRafWorldInfo& B)
	{
		return A.LastSaved > B.LastSaved;
	});
}

bool URafSaveSubsystem::GetWorldInfo(const FString& InWorldId, FRafWorldInfo& OutInfo)
{
	bool bFileExists = false;
	const URafWorldSaveGame* const Save = RafSaveSubsystemPrivate::ReadWorld(GetWorldFilePath(InWorldId), bFileExists);
	if (!Save)
	{
		return false;
	}

	OutInfo.WorldId = InWorldId;
	OutInfo.DisplayName = Save->WorldName.IsEmpty() ? InWorldId : Save->WorldName;
	OutInfo.MapPackage = Save->MapPackage;
	OutInfo.PlayTime = Save->PlayTime;
	OutInfo.LastSaved = Save->LastSaved;
	return true;
}

FString URafSaveSubsystem::MakeWorldId(const FString& Name)
{
	FString Id;
	for (const TCHAR Char : Name.TrimStartAndEnd())
	{
		const bool bAllowed = (Char >= TEXT('a') && Char <= TEXT('z')) || (Char >= TEXT('A') && Char <= TEXT('Z'))
			|| (Char >= TEXT('0') && Char <= TEXT('9')) || Char == TEXT('-') || Char == TEXT('_');
		Id.AppendChar(bAllowed ? Char : TEXT('_'));
	}

	return Id.Left(RafSaveSubsystemPrivate::MaxWorldIdLength);
}

void URafSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	TearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &URafSaveSubsystem::HandleWorldBeginTearDown);
	Status = TEXT("not saving: no world is open");
}

void URafSaveSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.Remove(TearDownHandle);

	// a write still running finishes before the game shuts down, so quitting never cuts a save short
	WaitForWrites();
	EndWorld();

	Super::Deinitialize();
}

void URafSaveSubsystem::BeginWorld(UWorld* InWorld, const FString& InWorldId, bool bPIEWorld)
{
	using namespace RafSaveSubsystemPrivate;

	EndWorld();

	// only the server saves
	if (!InWorld || InWorld->GetNetMode() == NM_Client)
	{
		return;
	}

	World = InWorld;

	if (InWorldId.IsEmpty())
	{
		Status = InWorld->IsPlayInEditor()
			? TEXT("not saving: Save In PIE is off (Editor Preferences > General > Raf Save)")
			: TEXT("not saving: no world was chosen");
		UE_LOG(LogRaf, Log, TEXT("Save: %s"), *Status);
		return;
	}

	const FString Path = GetWorldFilePath(InWorldId);
	const FString MapPackage = GetMapPackage(*InWorld);

	bool bFileExists = false;
	URafWorldSaveGame* const Loaded = ReadWorld(Path, bFileExists);

	// a save that exists but can't be used is never written over, so nothing in it is lost
	FString Refusal;
	if (!Loaded && bFileExists)
	{
		Refusal = TEXT("it can't be read");
	}
	else if (Loaded && Loaded->SaveVersion > ERafSaveVersion::Latest)
	{
		Refusal = FString::Printf(TEXT("a newer build saved it (save version %d, this build reads up to %d)"), Loaded->SaveVersion, static_cast<int32>(ERafSaveVersion::Latest));
	}
	else if (Loaded && Loaded->SaveVersion < ERafSaveVersion::Initial)
	{
		Refusal = FString::Printf(TEXT("its save version %d is unknown"), Loaded->SaveVersion);
	}
	else if (Loaded && !Loaded->MapPackage.IsEmpty() && Loaded->MapPackage != MapPackage)
	{
		Refusal = FString::Printf(TEXT("it plays on %s, not %s"), *Loaded->MapPackage, *MapPackage);
	}

	if (!Refusal.IsEmpty())
	{
		Status = FString::Printf(TEXT("not saving: world '%s' isn't loaded because %s"), *InWorldId, *Refusal);
		UE_LOG(LogRaf, Error, TEXT("Save: world '%s' (%s) isn't loaded because %s. This session starts fresh and doesn't save over it."),
			*InWorldId, *Path, *Refusal);
		return;
	}

	WorldId = InWorldId;

	if (Loaded)
	{
		// saves from older versions would be upgraded here, once there are any
		Save = Loaded;
		UE_LOG(LogRaf, Log, TEXT("Save: loaded world '%s' from %s: %d actors, %d destroyed placed actors, %d player records, %.0f min played"),
			*WorldId, *Path, Save->Actors.Num(), Save->DestroyedPlacedActors.Num(), Save->Players.Num(), Save->PlayTime / 60.0);
	}
	else
	{
		Save = NewObject<URafWorldSaveGame>(this);
		Save->WorldName = WorldId.Replace(TEXT("_"), TEXT(" "));
		Save->MapPackage = MapPackage;
		Save->bPIEWorld = bPIEWorld;
		UE_LOG(LogRaf, Log, TEXT("Save: starting new world '%s', saved to %s"), *WorldId, *Path);
	}

	PlayTimeAtStart = Save->PlayTime;
	bWaitingToApply = true;
	Status = FString::Printf(TEXT("world '%s'"), *WorldId);
}

void URafSaveSubsystem::ApplyWorld()
{
	using namespace RafSaveSubsystemPrivate;

	if (!bWaitingToApply)
	{
		return;
	}

	bWaitingToApply = false;

	UWorld* const CurrentWorld = World.Get();
	if (!CurrentWorld || !Save)
	{
		return;
	}

	// generated terrain is built after play starts, so what's restored onto it waits until it has collision
	bWaitForGround = static_cast<bool>(TActorIterator<ARafWorldGenerator>(CurrentWorld));

	TMap<FName, URafSaveComponent*> Placed;
	for (const TWeakObjectPtr<URafSaveComponent>& Weak : SaveComponents)
	{
		URafSaveComponent* const Component = Weak.Get();
		if (Component && IsValid(Component->GetOwner()) && Component->IsPlacedInLevel())
		{
			Placed.Add(Component->GetOwner()->GetFName(), Component);
		}
	}

	int32 DestroyedCount = 0;
	for (const FName& Name : Save->DestroyedPlacedActors)
	{
		URafSaveComponent* Component = nullptr;
		if (Placed.RemoveAndCopyValue(Name, Component))
		{
			Component->GetOwner()->Destroy();
			++DestroyedCount;
		}
	}

	int32 RestoredCount = 0;
	int32 SpawnedCount = 0;

	for (const FRafSavedActor& Record : Save->Actors)
	{
		if (Record.Id.IsPlaced())
		{
			if (URafSaveComponent* const Component = Placed.FindRef(Record.Id.PlacedName))
			{
				RestoreActor(*Component->GetOwner(), Record, true);
				++RestoredCount;
			}
			else
			{
				// World Partition may still load it, and otherwise its record is kept rather than lost
				PendingPlacedActors.Add(Record.Id.PlacedName, Record);
			}
		}
		else if (SpawnSavedActor(*CurrentWorld, Record))
		{
			++SpawnedCount;
		}
		else
		{
			UnspawnedActors.Add(Record);
		}
	}

	UE_LOG(LogRaf, Log, TEXT("Save: restored world '%s': %d placed actors, %d spawned again, %d destroyed placed actors removed"),
		*WorldId, RestoredCount, SpawnedCount, DestroyedCount);

	if (PendingPlacedActors.Num() > 0)
	{
		TArray<FName> Names;
		PendingPlacedActors.GetKeys(Names);
		UE_LOG(LogRaf, Warning, TEXT("Save: %d saved placed actors aren't in the level: %s. They're restored if they turn up, and their records are kept."),
			Names.Num(), *FString::JoinBy(Names, TEXT(", "), [](const FName& Name) { return Name.ToString(); }));
	}
}

void URafSaveSubsystem::AddPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId, const FString& Options)
{
	if (!Player || !Save)
	{
		return;
	}

	FString Key;

#if !UE_BUILD_SHIPPING
	// PIE and the Null subsystem give players new IDs every run, so development builds send a stable test key.
	// Shipping builds never trust one: a client could claim another player's key
	Key = UGameplayStatics::ParseOption(Options, PlayerKeyOption);
#endif

	if (Key.IsEmpty() && UniqueId.IsValid())
	{
		Key = FString::Printf(TEXT("%s:%s"), *UniqueId.GetType().ToString(), *UniqueId.ToString());
	}

	if (Key.IsEmpty())
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: player '%s' has no ID, so their progress isn't saved"), *Player->GetName());
		return;
	}

	for (const TPair<TObjectKey<AController>, FString>& Pair : PlayerKeys)
	{
		if (Pair.Value == Key && Pair.Key.ResolveObjectPtr())
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: two players have the key '%s', so only the first one's progress is saved"), *Key);
			return;
		}
	}

	PlayerKeys.Add(TObjectKey<AController>(Player), Key);
	UE_LOG(LogRaf, Log, TEXT("Save: player '%s' %s"), *Key, Save->Players.Contains(Key) ? TEXT("has a saved record") : TEXT("is new to this world"));
}

void URafSaveSubsystem::RemovePlayer(AController* Player)
{
	FString Key;
	if (Player && PlayerKeys.RemoveAndCopyValue(TObjectKey<AController>(Player), Key))
	{
		// restored again on their next visit, from the record stored when they left
		AppliedPlayers.Remove(Key);
	}
}

bool URafSaveSubsystem::GetPlayerSpawnTransform(const AController* Player, FTransform& OutTransform) const
{
	const FRafSavedPlayer* const Record = FindRecordToRestore(Player);
	if (!Record || !Record->bHasTransform)
	{
		return false;
	}

	FTransform SpawnTransform = Record->Transform;

	if (Record->Vehicle.IsValid())
	{
		if (const AActor* const Vehicle = FindSavedActor(Record->Vehicle))
		{
			// the vehicle may have moved on since the player left, so they come back to their spot aboard it
			SpawnTransform = Record->VehicleTransform * Vehicle->GetActorTransform();
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: '%s' was aboard %s, which isn't in the world, so they return where they were saved"),
				*Record->DisplayName, *Record->Vehicle.ToString());
		}
	}

	// characters stand upright: gravity doesn't follow a vehicle's tilt yet
	OutTransform = FTransform(FRotator(0.0, SpawnTransform.Rotator().Yaw, 0.0), SpawnTransform.GetLocation());
	return true;
}

void URafSaveSubsystem::ApplyPlayer(AController* Player)
{
	using namespace RafSaveSubsystemPrivate;

	const FString* const Key = FindPlayerKey(Player);
	APawn* const Pawn = Player ? Player->GetPawn() : nullptr;
	if (!Save || !Key || !Pawn || AppliedPlayers.Contains(*Key))
	{
		return;
	}

	AppliedPlayers.Add(*Key);

	const FRafSavedPlayer* const Record = Save->Players.Find(*Key);
	if (!Record)
	{
		return;
	}

	// BeginPlay gave the pawn its defaults, such as starting items; the record replaces them
	URafWorldSaveGame::ReadFields(*Pawn, Record->PawnData);

	TArray<UObject*> Restored;
	Restored.Add(Pawn);
	ReadObjects(*Pawn, Record->Objects, Restored);
	NotifyLoaded(Restored);

	// the view they had, turned with their vehicle if it turned since
	FQuat View = Record->ViewRotation.Quaternion();
	const AActor* const Vehicle = Record->Vehicle.IsValid() ? FindSavedActor(Record->Vehicle) : nullptr;
	if (Vehicle)
	{
		View = Vehicle->GetActorQuat() * Record->VehicleViewRotation;
	}

	FRotator ViewRotation = View.Rotator();
	ViewRotation.Roll = 0.0;
	Player->SetControlRotation(ViewRotation);
	Player->ClientSetRotation(ViewRotation, true);

	// aboard, the vehicle's deck is under them already; on generated terrain, the ground may not be built yet. In water
	// they swim: there's no ground to wait for, and basing a swimmer on the hull would carry it along with the vehicle
	const URafWaterSubsystem* const Water = URafWaterSubsystem::Get(Pawn);
	if (!Water || !Water->IsInWater(Pawn->GetActorLocation()))
	{
		if (!Vehicle)
		{
			HoldUntilGround(*Pawn, FVector::ZeroVector, FVector::ZeroVector);
		}
		else if (ACharacter* const Character = Cast<ACharacter>(Pawn))
		{
			KeepRiding(*Character, *Vehicle);
		}
	}

	UE_LOG(LogRaf, Log, TEXT("Save: restored player '%s' (%s)%s"), *Record->DisplayName, **Key,
		Record->Vehicle.IsValid() ? *FString::Printf(TEXT(" aboard %s"), *Record->Vehicle.ToString()) : TEXT(""));
}

void URafSaveSubsystem::StorePlayer(AController* Player)
{
	using namespace RafSaveSubsystemPrivate;

	if (!CanSave())
	{
		return;
	}

	const FString* const Key = FindPlayerKey(Player);
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;

	// a player in raf.Debug.Noclip has let go of their character, which waits hidden where they left it
	if (const ARafPlayerController* const RafPlayer = Pawn ? nullptr : Cast<ARafPlayerController>(Player))
	{
		Pawn = RafPlayer->GetNoclipCharacter();
	}

	if (!Key || !IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
	{
		return;
	}

	// a record that wasn't restored onto this pawn, such as a player who left before spawning, stays as it was
	if (!AppliedPlayers.Contains(*Key) && Save->Players.Contains(*Key))
	{
		return;
	}

	FRafSavedPlayer Record;
	const APlayerState* const PlayerState = Player->GetPlayerState<APlayerState>();
	Record.DisplayName = PlayerState ? PlayerState->GetPlayerName() : Player->GetName();
	Record.bHasTransform = true;
	Record.Transform = Pawn->GetActorTransform();
	Record.ViewRotation = Player->GetControlRotation();

	const URafVehiclePassengerComponent* const Passenger = Pawn->FindComponentByClass<URafVehiclePassengerComponent>();
	const ARafVehicle* const Vehicle = Passenger ? Passenger->GetVehicle() : nullptr;
	const URafSaveComponent* const VehicleSave = Vehicle ? Vehicle->FindComponentByClass<URafSaveComponent>() : nullptr;
	if (VehicleSave)
	{
		// vehicles move under everything, so the place aboard is kept relative to the vehicle
		Record.Vehicle = VehicleSave->GetSaveId();
		Record.VehicleTransform = Record.Transform.GetRelativeTransform(Vehicle->GetActorTransform());
		Record.VehicleViewRotation = Vehicle->GetActorQuat().Inverse() * Record.ViewRotation.Quaternion();
	}

	if (URafWorldSaveGame::HasSaveGameFields(Pawn->GetClass()))
	{
		URafWorldSaveGame::WriteFields(*Pawn, Record.PawnData);
	}

	WriteObjects(*Pawn, Record.Objects);
	Save->Players.Add(*Key, MoveTemp(Record));
}

bool URafSaveSubsystem::SaveWorld(const TCHAR* Reason, bool bWaitForWrite)
{
	using namespace RafSaveSubsystemPrivate;

	if (!CanSave())
	{
		return false;
	}

	GatherWorld();

	// serialized here, on the game thread, as one snapshot; only the file write runs in the background
	TSharedRef<TArray<uint8>> Bytes = MakeShared<TArray<uint8>>();
	if (!UGameplayStatics::SaveGameToMemory(Save, *Bytes))
	{
		UE_LOG(LogRaf, Error, TEXT("Save: couldn't serialize world '%s'"), *WorldId);
		return false;
	}

	const FString Path = GetWorldFilePath(WorldId);
	const FString Summary = FString::Printf(TEXT("world '%s' (%s): %d actors, %d player records, %d KB"),
		*WorldId, Reason, Save->Actors.Num(), Save->Players.Num(), FMath::DivideAndRoundUp(Bytes->Num(), 1024));

	auto Write = [Bytes, Path, Summary]()
	{
		if (WriteFileSafely(Path, *Bytes))
		{
			UE_LOG(LogRaf, Log, TEXT("Save: saved %s"), *Summary);
		}
		else
		{
			UE_LOG(LogRaf, Error, TEXT("Save: couldn't write %s to %s"), *Summary, *Path);
		}
	};

	// one write at a time and in order, so an older save never lands after a newer one
	if (LastWrite.IsValid())
	{
		LastWrite = UE::Tasks::Launch(TEXT("RafSaveWorld"), MoveTemp(Write), UE::Tasks::Prerequisites(LastWrite));
	}
	else
	{
		LastWrite = UE::Tasks::Launch(TEXT("RafSaveWorld"), MoveTemp(Write));
	}

	LastSaveText = FString::Printf(TEXT("%s (%s)"), *FDateTime::Now().ToString(TEXT("%H:%M:%S")), Reason);

	if (bWaitForWrite)
	{
		WaitForWrites();
	}

	return true;
}

void URafSaveSubsystem::RegisterSaveComponent(URafSaveComponent& Component)
{
	AActor* const Owner = Component.GetOwner();

	// worlds that aren't open for saving, such as the main menu's, aren't tracked
	if (!Owner || !World.IsValid() || Owner->GetWorld() != World.Get())
	{
		return;
	}

	SaveComponents.AddUnique(&Component);

	// a placed actor that turns up after the world was restored, such as one that World Partition loads later
	if (Save && !bWaitingToApply && Component.IsPlacedInLevel())
	{
		const FName Name = Owner->GetFName();
		if (Save->DestroyedPlacedActors.Contains(Name))
		{
			Owner->Destroy();
			return;
		}

		FRafSavedActor Record;
		if (PendingPlacedActors.RemoveAndCopyValue(Name, Record))
		{
			RestoreActor(*Owner, Record, true);
		}
	}
}

void URafSaveSubsystem::UnregisterSaveComponent(URafSaveComponent& Component, bool bDestroyed)
{
	SaveComponents.Remove(&Component);

	if (bDestroyed && Save && Component.IsPlacedInLevel())
	{
		if (const AActor* const Owner = Component.GetOwner())
		{
			Save->DestroyedPlacedActors.AddUnique(Owner->GetFName());
		}
	}
}

bool URafSaveSubsystem::IsSaving() const
{
	return CanSave();
}

void URafSaveSubsystem::GetSaveComponents(TArray<URafSaveComponent*>& OutComponents) const
{
	for (const TWeakObjectPtr<URafSaveComponent>& Weak : SaveComponents)
	{
		if (URafSaveComponent* const Component = Weak.Get())
		{
			OutComponents.Add(Component);
		}
	}
}

FString URafSaveSubsystem::GetPlayerKey(const AController* Player) const
{
	const FString* const Key = FindPlayerKey(Player);
	return Key ? *Key : FString();
}

bool URafSaveSubsystem::CanSave() const
{
	// before the world is restored, a save would replace the loaded world with the level's defaults
	return Save != nullptr && !bWaitingToApply && World.IsValid();
}

void URafSaveSubsystem::EndWorld()
{
	if (UWorld* const CurrentWorld = World.Get())
	{
		CurrentWorld->GetTimerManager().ClearTimer(HoldTimer);
	}

	HoldTimer.Invalidate();
	HeldActors.Reset();
	bWaitForGround = false;
	World = nullptr;
	WorldId.Reset();
	Save = nullptr;
	bWaitingToApply = false;
	PlayTimeAtStart = 0.0;
	LastSaveText.Reset();
	SaveComponents.Reset();
	PendingPlacedActors.Reset();
	UnspawnedActors.Reset();
	ActorsSavedByOthers.Reset();
	PlayerKeys.Reset();
	AppliedPlayers.Reset();
	Status = TEXT("not saving: no world is open");
}

void URafSaveSubsystem::WaitForWrites()
{
	if (LastWrite.IsValid())
	{
		LastWrite.Wait();
	}
}

void URafSaveSubsystem::HandleWorldBeginTearDown(UWorld* TearingDownWorld)
{
	if (!TearingDownWorld || TearingDownWorld != World.Get())
	{
		return;
	}

	// the last moment the world is whole: next, its actors are destroyed and its players disconnected.
	// Waits for the write, since the game may be quitting
	SaveWorld(TEXT("closing"), true);
	EndWorld();
}

void URafSaveSubsystem::GatherWorld()
{
	using namespace RafSaveSubsystemPrivate;

	// whatever keeps other objects' state in its own fields brings it up to date first
	OnGatheringWorld.Broadcast();

	Save->Actors.Reset();

	for (const TWeakObjectPtr<URafSaveComponent>& Weak : SaveComponents)
	{
		const URafSaveComponent* const Component = Weak.Get();
		AActor* const Owner = Component ? Component->GetOwner() : nullptr;
		// an actor another object saves, such as a megastructure and what's attached to it, has no record of its own
		if (!IsValid(Owner) || Owner->IsActorBeingDestroyed() || IsPlayerPawn(*Owner) || IsSavedByOther(*Owner))
		{
			continue;
		}

		GatherActor(*Component, *Owner, Save->Actors.AddDefaulted_GetRef());
	}

	// records of actors that aren't in the world now are kept as they were
	for (const TPair<FName, FRafSavedActor>& Pending : PendingPlacedActors)
	{
		Save->Actors.Add(Pending.Value);
	}

	Save->Actors.Append(UnspawnedActors);

	for (const TPair<TObjectKey<AController>, FString>& Pair : PlayerKeys)
	{
		if (AController* const Player = Pair.Key.ResolveObjectPtr())
		{
			StorePlayer(Player);
		}
	}

	UWorld* const CurrentWorld = World.Get();

	// the terrain is built from the seed alone, so the seed is all of it that needs saving
	for (TActorIterator<ARafWorldGenerator> It(CurrentWorld); It; ++It)
	{
		if (It->GetSeed() != 0)
		{
			Save->Seed = It->GetSeed();
			break;
		}
	}

	Save->SaveVersion = ERafSaveVersion::Latest;
	Save->MapPackage = GetMapPackage(*CurrentWorld);
	Save->LastSaved = FDateTime::UtcNow();
	Save->PlayTime = PlayTimeAtStart + CurrentWorld->GetRealTimeSeconds();
}

int32 URafSaveSubsystem::GetSavedSeed() const
{
	return Save ? Save->Seed : 0;
}

void URafSaveSubsystem::RestoreActor(AActor& Actor, const FRafSavedActor& Record, bool bReadActorFields)
{
	using namespace RafSaveSubsystemPrivate;

	URafSaveComponent* const Component = Actor.FindComponentByClass<URafSaveComponent>();

	if (Record.bHasTransform && (!Component || Component->bSaveTransform) && !Actor.GetAttachParentActor())
	{
		// a teleport, so a simulated body jumps there instead of sweeping through whatever is in between
		Actor.SetActorTransform(Record.Transform, false, nullptr, ETeleportType::TeleportPhysics);

		if (UPrimitiveComponent* const Root = GetSimulatingRoot(Actor))
		{
			Root->SetPhysicsLinearVelocity(Record.bHasVelocity ? Record.LinearVelocity : FVector::ZeroVector);
			Root->SetPhysicsAngularVelocityInDegrees(Record.bHasVelocity ? Record.AngularVelocity : FVector::ZeroVector);
		}
	}

	if (bReadActorFields)
	{
		URafWorldSaveGame::ReadFields(Actor, Record.Data);
	}

	TArray<UObject*> Restored;
	Restored.Add(&Actor);
	ReadObjects(Actor, Record.Objects, Restored);
	NotifyLoaded(Restored);

	if (Component)
	{
		Component->OnLoaded.Broadcast();
	}

	// a body with gravity, such as a drop, would fall through terrain that isn't built yet; one without, such as the
	// floating test vehicle, stays where it is anyway. A load hook may have removed the actor
	const UPrimitiveComponent* const Root = IsValid(&Actor) ? GetSimulatingRoot(Actor) : nullptr;
	if (Root && Root->IsGravityEnabled() && !Actor.IsActorBeingDestroyed())
	{
		HoldUntilGround(Actor, Record.bHasVelocity ? Record.LinearVelocity : FVector::ZeroVector, Record.bHasVelocity ? Record.AngularVelocity : FVector::ZeroVector);
	}
}

void URafSaveSubsystem::HoldUntilGround(AActor& Actor, const FVector& LinearVelocity, const FVector& AngularVelocity)
{
	using namespace RafSaveSubsystemPrivate;

	UWorld* const CurrentWorld = World.Get();
	if (!bWaitForGround || !CurrentWorld || HasGroundBelow(Actor))
	{
		return;
	}

	FHeldActor& Held = HeldActors.AddDefaulted_GetRef();
	Held.Actor = &Actor;
	Held.StartTime = CurrentWorld->GetTimeSeconds();
	Held.LinearVelocity = LinearVelocity;
	Held.AngularVelocity = AngularVelocity;

	ACharacter* const Character = Cast<ACharacter>(&Actor);
	if (Character && Character->GetCharacterMovement())
	{
		// the owning client gets the frozen movement through the server's corrections
		Held.bCharacter = true;
		Character->GetCharacterMovement()->DisableMovement();
	}
	else if (UPrimitiveComponent* const Root = GetSimulatingRoot(Actor))
	{
		Root->SetSimulatePhysics(false);
	}
	else
	{
		HeldActors.Pop();
		return;
	}

	if (!HoldTimer.IsValid())
	{
		CurrentWorld->GetTimerManager().SetTimer(HoldTimer, FTimerDelegate::CreateUObject(this, &URafSaveSubsystem::UpdateHeldActors), HoldCheckInterval, true);
	}

	UE_LOG(LogRaf, Log, TEXT("Save: '%s' waits for the terrain under it at %s"), *Actor.GetName(), *Actor.GetActorLocation().ToCompactString());
}

void URafSaveSubsystem::UpdateHeldActors()
{
	UWorld* const CurrentWorld = World.Get();
	if (!CurrentWorld)
	{
		return;
	}

	const float Timeout = GetDefault<URafSaveSettings>()->GroundWaitTimeout;

	for (int32 Index = HeldActors.Num() - 1; Index >= 0; --Index)
	{
		const FHeldActor Held = HeldActors[Index];
		AActor* const Actor = Held.Actor.Get();
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			HeldActors.RemoveAtSwap(Index);
			continue;
		}

		const double Waited = CurrentWorld->GetTimeSeconds() - Held.StartTime;
		const bool bHasGround = HasGroundBelow(*Actor);
		if (!bHasGround && Waited < Timeout)
		{
			continue;
		}

		if (Held.bCharacter)
		{
			if (UCharacterMovementComponent* const Movement = Cast<ACharacter>(Actor)->GetCharacterMovement())
			{
				Movement->SetDefaultMovementMode();
			}
		}
		else if (UPrimitiveComponent* const Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent()))
		{
			Root->SetSimulatePhysics(true);
			Root->SetPhysicsLinearVelocity(Held.LinearVelocity);
			Root->SetPhysicsAngularVelocityInDegrees(Held.AngularVelocity);
		}

		if (bHasGround)
		{
			UE_LOG(LogRaf, Log, TEXT("Save: '%s' has its ground after %.1f s"), *Actor->GetName(), Waited);
		}
		else
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: '%s' found no ground within %.0f cm after %.0f s, so it's let go anyway"),
				*Actor->GetName(), GetDefault<URafSaveSettings>()->GroundCheckDistance, Waited);
		}

		HeldActors.RemoveAtSwap(Index);
	}

	if (HeldActors.IsEmpty())
	{
		CurrentWorld->GetTimerManager().ClearTimer(HoldTimer);
	}
}

bool URafSaveSubsystem::HasGroundBelow(const AActor& Actor) const
{
	const UWorld* const CurrentWorld = World.Get();
	if (!CurrentWorld)
	{
		return true;
	}

	// terrain chunks are WorldStatic, and block traces only once their collision has cooked. Vehicle decks
	// (VehiclePassenger) are WorldDynamic, so a player put back at a Player Start aboard counts as standing too
	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);

	const FVector Start = Actor.GetActorLocation();
	const FVector End = Start - FVector(0.0, 0.0, GetDefault<URafSaveSettings>()->GroundCheckDistance);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(RafSaveGround), false, &Actor);
	return CurrentWorld->LineTraceTestByObjectType(Start, End, ObjectTypes, Params);
}

AActor* URafSaveSubsystem::SpawnSavedActor(UWorld& InWorld, const FRafSavedActor& Record)
{
	FSoftClassPath ClassPath = Record.Class;
	ClassPath.FixupCoreRedirects();

	UClass* const Class = ClassPath.TryLoadClass<AActor>();
	if (!Class || !Record.Id.SpawnedId.IsValid())
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: can't spawn saved actor %s again: class '%s' doesn't exist. Its record is kept."),
			*Record.Id.ToString(), *Record.Class.ToString());
		return nullptr;
	}

	const FTransform SpawnTransform = Record.bHasTransform ? Record.Transform : FTransform::Identity;
	AActor* const Actor = InWorld.SpawnActorDeferred<AActor>(Class, SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Actor)
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: couldn't spawn saved actor %s of class '%s' again. Its record is kept."), *Record.Id.ToString(), *GetNameSafe(Class));
		return nullptr;
	}

	// the actor's own fields go in before it finishes spawning, like Expose on Spawn values, so its construction
	// script and BeginPlay already see them; a drop shows its item's mesh at once
	URafWorldSaveGame::ReadFields(*Actor, Record.Data);
	Actor->FinishSpawning(SpawnTransform);

	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
	{
		return nullptr;
	}

	if (URafSaveComponent* const Component = Actor->FindComponentByClass<URafSaveComponent>())
	{
		// replaces the new ID it got in BeginPlay, so it's the same actor to the save
		Component->SetSpawnedId(Record.Id.SpawnedId);
	}
	else
	{
		UE_LOG(LogRaf, Warning, TEXT("Save: '%s' has no Raf Save component anymore, so it won't be saved again"), *Actor->GetName());
	}

	RestoreActor(*Actor, Record, false);
	return Actor;
}

AActor* URafSaveSubsystem::FindSavedActor(const FRafSaveId& Id) const
{
	for (const TWeakObjectPtr<URafSaveComponent>& Weak : SaveComponents)
	{
		const URafSaveComponent* const Component = Weak.Get();
		AActor* const Owner = Component ? Component->GetOwner() : nullptr;
		if (IsValid(Owner) && Component->GetSaveId() == Id)
		{
			return Owner;
		}
	}

	return nullptr;
}

const FString* URafSaveSubsystem::FindPlayerKey(const AController* Player) const
{
	return Player ? PlayerKeys.Find(TObjectKey<AController>(Player)) : nullptr;
}

const FRafSavedPlayer* URafSaveSubsystem::FindRecordToRestore(const AController* Player) const
{
	const FString* const Key = FindPlayerKey(Player);
	if (!Save || !Key || AppliedPlayers.Contains(*Key))
	{
		return nullptr;
	}

	return Save->Players.Find(*Key);
}
