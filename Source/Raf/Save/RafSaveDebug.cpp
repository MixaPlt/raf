// Development tools for the world save: a readout on the host's screen and console commands. None of this exists
// in shipping builds, and raf.Save.DeletePIEWorld only in the editor.

#include "RafSaveSubsystem.h"
#include "RafSaveComponent.h"
#include "RafWorldSaveGame.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/OutputDevice.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Raf.h"

#if WITH_EDITOR
#include "RafSaveEditorSettings.h"
#endif

#if !UE_BUILD_SHIPPING

namespace RafSaveDebug
{
	TAutoConsoleVariable<bool> CVarDebugSave(
		TEXT("raf.Save.Debug"),
		false,
		TEXT("On the host's screen, shows what the world save is doing and labels every actor it saves with its save ID."));

	/** Describes the open world: status, file, last save and the player records */
	void DescribeWorld(const URafSaveSubsystem& Saves, TArray<FString>& OutLines)
	{
		OutLines.Add(Saves.GetStatus());

		const URafWorldSaveGame* const Save = Saves.GetSave();
		if (!Save)
		{
			return;
		}

		OutLines.Add(FString::Printf(TEXT("File: %s"), *FPaths::ConvertRelativePathToFull(URafSaveSubsystem::GetWorldFilePath(Saves.GetWorldId()))));
		OutLines.Add(FString::Printf(TEXT("Last saved: %s"), Saves.GetLastSaveText().IsEmpty() ? TEXT("not yet this session") : *Saves.GetLastSaveText()));
		OutLines.Add(FString::Printf(TEXT("Saved state: %d actors, %d destroyed placed actors, %d player records, %.0f min played"),
			Save->Actors.Num(), Save->DestroyedPlacedActors.Num(), Save->Players.Num(), Save->PlayTime / 60.0));

		for (const TPair<FString, FRafSavedPlayer>& Pair : Save->Players)
		{
			const FRafSavedPlayer& Record = Pair.Value;
			OutLines.Add(FString::Printf(TEXT("    player %s '%s' at %s%s"), *Pair.Key, *Record.DisplayName, *Record.Transform.GetLocation().ToCompactString(),
				Record.Vehicle.IsValid() ? *FString::Printf(TEXT(", aboard %s"), *Record.Vehicle.ToString()) : TEXT("")));
		}
	}

	/** Draws the readout on the host's screen and a label over each saved actor */
	void DrawHUD(AHUD* HUD, UCanvas* Canvas)
	{
		if (!CVarDebugSave.GetValueOnGameThread() || !HUD || !Canvas || !GEngine)
		{
			return;
		}

		UWorld* const World = HUD->GetWorld();
		const URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(World);
		const bool bIsClient = !World || World->GetNetMode() == NM_Client;

		TArray<FString> Lines;
		Lines.Add(TEXT("World save (raf.Save.Debug)"));
		if (bIsClient)
		{
			Lines.Add(TEXT("The host saves the world: turn this on in the host's window"));
		}
		else if (Saves)
		{
			DescribeWorld(*Saves, Lines);
		}

		UFont* const Font = GEngine->GetSmallFont();
		const float LineHeight = Font ? Font->GetMaxCharHeight() + 2.0f : 14.0f;

		// the right half, so it doesn't cover raf.Inventory.Debug's readout on the left
		const float X = Canvas->ClipX * 0.5f;
		float Y = 120.0f;

		for (int32 LineIndex = 0; LineIndex < Lines.Num(); ++LineIndex)
		{
			Canvas->SetDrawColor(LineIndex == 0 ? FColor::Yellow : FColor::White);
			Canvas->DrawText(Font, Lines[LineIndex], X, Y);
			Y += LineHeight;
		}

		if (bIsClient || !Saves)
		{
			return;
		}

		// the canvas passed in is the debug canvas, which has no view to project with, so AHUD::Project does that
		TArray<URafSaveComponent*> Components;
		Saves->GetSaveComponents(Components);

		Canvas->SetDrawColor(FColor::Green);
		for (const URafSaveComponent* const Component : Components)
		{
			const AActor* const Owner = Component->GetOwner();
			if (!Owner)
			{
				continue;
			}

			// above raf.Inventory.Debug's drop labels
			const FVector ScreenLocation = HUD->Project(Owner->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f));
			if (ScreenLocation.Z <= 0.0f)
			{
				continue;
			}

			const FString Label = FString::Printf(TEXT("save: %s"), *Component->GetSaveId().ToString());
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

	void SaveNow(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			Ar.Logf(TEXT("%s raf.Save.Now: only the host saves the world"), RafMachineTag(World));
			return;
		}

		URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(World);
		if (!Saves || !Saves->SaveWorld(TEXT("console")))
		{
			Ar.Logf(TEXT("%s raf.Save.Now: nothing was saved: %s"), RafMachineTag(World), Saves ? *Saves->GetStatus() : TEXT("no world save here"));
			return;
		}

		Ar.Logf(TEXT("%s raf.Save.Now: saving world '%s'. LogRaf says when the file is written."), RafMachineTag(World), *Saves->GetWorldId());
	}

	void Info(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (!World || World->GetNetMode() == NM_Client)
		{
			Ar.Logf(TEXT("%s raf.Save.Info: only the host has the world save"), RafMachineTag(World));
			return;
		}

		const URafSaveSubsystem* const Saves = URafSaveSubsystem::Get(World);
		if (!Saves)
		{
			Ar.Logf(TEXT("%s raf.Save.Info: no world save here"), RafMachineTag(World));
			return;
		}

		TArray<FString> Lines;
		DescribeWorld(*Saves, Lines);

		if (const URafWorldSaveGame* const Save = Saves->GetSave())
		{
			for (const FRafSavedActor& Record : Save->Actors)
			{
				TArray<FString> Keys;
				for (const FRafSavedObject& Object : Record.Objects)
				{
					Keys.Add(Object.Key);
				}

				Lines.Add(FString::Printf(TEXT("    actor %s%s at %s, %.0f cm/s; objects: %s"),
					*Record.Id.ToString(),
					Record.Id.IsPlaced() ? TEXT("") : *FString::Printf(TEXT(" (%s)"), *Record.Class.GetAssetName()),
					Record.bHasTransform ? *Record.Transform.GetLocation().ToCompactString() : TEXT("(no transform)"),
					Record.LinearVelocity.Size(),
					Keys.IsEmpty() ? TEXT("none") : *FString::Join(Keys, TEXT(", "))));
			}

			for (const FName& Name : Save->DestroyedPlacedActors)
			{
				Lines.Add(FString::Printf(TEXT("    destroyed placed actor %s"), *Name.ToString()));
			}
		}

		// to the log as well, so results from every PIE window end up in one place
		UE_LOG(LogRaf, Display, TEXT("%s World save:"), RafMachineTag(World));
		for (const FString& Line : Lines)
		{
			UE_LOG(LogRaf, Display, TEXT("  %s"), *Line);
		}

		Ar.Logf(TEXT("%s raf.Save.Info: %s"), RafMachineTag(World), *Saves->GetStatus());
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice SaveNowCommand(
		TEXT("raf.Save.Now"),
		TEXT("raf.Save.Now: saves the world now. Host only."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&SaveNow));

	FAutoConsoleCommandWithWorldArgsAndOutputDevice InfoCommand(
		TEXT("raf.Save.Info"),
		TEXT("raf.Save.Info: logs the world save's state to LogRaf: the world, its file, the saved actors and player records. Host only."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Info));

#if WITH_EDITOR
	void DeletePIEWorld(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		// PIE writes its world when it ends, which would bring the file back
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE)
			{
				Ar.Log(TEXT("raf.Save.DeletePIEWorld: stop PIE first"));
				return;
			}
		}

		FString MapShortName = Args.IsEmpty() ? FString() : Args[0];
		if (MapShortName.IsEmpty())
		{
			if (!World || World->WorldType != EWorldType::Editor)
			{
				Ar.Log(TEXT("raf.Save.DeletePIEWorld: no map open in the editor; name one, such as Lvl_WorldGenTest"));
				return;
			}
			MapShortName = FPackageName::GetShortName(World->GetOutermost()->GetName());
		}

		const FString WorldId = URafSaveSubsystem::MakeWorldId(GetDefault<URafSaveEditorSettings>()->GetPIEWorldName(MapShortName));
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::GetPath(URafSaveSubsystem::GetWorldFilePath(WorldId)));
		if (!IFileManager::Get().DirectoryExists(*Folder))
		{
			Ar.Logf(TEXT("raf.Save.DeletePIEWorld: no saved world '%s' (%s)"), *WorldId, *Folder);
			return;
		}

		if (!IFileManager::Get().DeleteDirectory(*Folder, false, true))
		{
			UE_LOG(LogRaf, Warning, TEXT("Save: couldn't delete PIE world '%s' (%s)"), *WorldId, *Folder);
			return;
		}

		UE_LOG(LogRaf, Display, TEXT("Save: deleted PIE world '%s' (%s)"), *WorldId, *Folder);
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice DeletePIEWorldCommand(
		TEXT("raf.Save.DeletePIEWorld"),
		TEXT("raf.Save.DeletePIEWorld [Map]: deletes the world PIE continues in the map open in the editor, or in the named map, so the next PIE there starts a new world. Editor only, with PIE stopped."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&DeletePIEWorld));
#endif // WITH_EDITOR
}

#endif // !UE_BUILD_SHIPPING
