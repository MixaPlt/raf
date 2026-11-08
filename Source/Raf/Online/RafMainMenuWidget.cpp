#include "RafMainMenuWidget.h"
#include "RafSaveSubsystem.h"
#include "RafSessionSubsystem.h"
#include "RafSettingsWidget.h"
#include "RafWorldEntryWidget.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"

void URafMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (HostButton)
	{
		HostButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleHostClicked);
	}

	if (QuitButton)
	{
		QuitButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleQuitClicked);
	}

	if (SettingsButton)
	{
		SettingsButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleSettingsClicked);
	}

	if (SettingsBackButton)
	{
		SettingsBackButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleSettingsBackClicked);
	}

	if (SettingsPanel)
	{
		SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (LoadButton)
	{
		LoadButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleLoadClicked);
	}

	if (LoadBackButton)
	{
		LoadBackButton->OnClicked.AddUniqueDynamic(this, &URafMainMenuWidget::HandleLoadBackClicked);
	}

	if (LoadPanel)
	{
		LoadPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (URafSessionSubsystem* Sessions = GetSessionSubsystem())
	{
		Sessions->OnStatusChanged.AddUniqueDynamic(this, &URafMainMenuWidget::HandleStatusChanged);
	}

	// shows why the last game ended, if it did
	HandleStatusChanged();
}

void URafMainMenuWidget::NativeDestruct()
{
	if (URafSessionSubsystem* Sessions = GetSessionSubsystem())
	{
		Sessions->OnStatusChanged.RemoveDynamic(this, &URafMainMenuWidget::HandleStatusChanged);
	}

	Super::NativeDestruct();
}

void URafMainMenuWidget::HandleHostClicked()
{
	if (URafSessionSubsystem* Sessions = GetSessionSubsystem())
	{
		Sessions->HostGame();
	}
}

void URafMainMenuWidget::HandleQuitClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}

void URafMainMenuWidget::HandleStatusChanged()
{
	const URafSessionSubsystem* Sessions = GetSessionSubsystem();
	const bool bBusy = Sessions && Sessions->IsBusy();
	const FText Status = Sessions ? Sessions->GetStatusText() : FText::GetEmpty();

	if (HostButton)
	{
		HostButton->SetIsEnabled(Sessions && !bBusy);
	}

	if (LoadButton)
	{
		LoadButton->SetIsEnabled(Sessions && !bBusy);
	}

	if (StatusText)
	{
		StatusText->SetText(Status);
	}

	OnSessionStatusChanged(bBusy, Status);
}

FReply URafMainMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// a key capture on the settings screen takes Esc itself, so this only sees Esc outside one
	if (InKeyEvent.GetKey() == EKeys::Escape && IsShowingSettings())
	{
		HandleSettingsBackClicked();
		return FReply::Handled();
	}

	if (InKeyEvent.GetKey() == EKeys::Escape && IsShowingLoad())
	{
		HideLoad();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URafMainMenuWidget::HandleSettingsClicked()
{
	if (!SettingsPanel)
	{
		return;
	}

	SettingsPanel->SetVisibility(ESlateVisibility::Visible);

	if (SettingsScreen)
	{
		SettingsScreen->BeginEditing();
	}
}

void URafMainMenuWidget::HandleSettingsBackClicked()
{
	if (!IsShowingSettings())
	{
		return;
	}

	if (!SettingsScreen || SettingsScreen->RequestLeave(true, FSimpleDelegate::CreateUObject(this, &URafMainMenuWidget::HideSettings)))
	{
		HideSettings();
	}
}

void URafMainMenuWidget::HideSettings()
{
	if (SettingsPanel)
	{
		SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	// UI-only input sends keys to the focused widget, so the menu takes focus back for Esc and the buttons
	SetFocus();
}

bool URafMainMenuWidget::IsShowingSettings() const
{
	return SettingsPanel && SettingsPanel->GetVisibility() != ESlateVisibility::Collapsed && SettingsPanel->GetVisibility() != ESlateVisibility::Hidden;
}

void URafMainMenuWidget::HandleLoadClicked()
{
	if (!LoadPanel)
	{
		return;
	}

	// read every time it opens, so worlds saved since show up
	RefreshWorldList();
	LoadPanel->SetVisibility(ESlateVisibility::Visible);
}

void URafMainMenuWidget::HandleLoadBackClicked()
{
	HideLoad();
}

void URafMainMenuWidget::HandleWorldPicked(const FString& WorldId)
{
	HideLoad();

	if (URafSessionSubsystem* const Sessions = GetSessionSubsystem())
	{
		Sessions->HostWorld(WorldId);
	}
}

void URafMainMenuWidget::RefreshWorldList()
{
	if (!WorldList)
	{
		return;
	}

	WorldList->ClearChildren();

	TArray<FRafWorldInfo> Worlds;
	URafSaveSubsystem::ListWorlds(Worlds);

	const TSubclassOf<URafWorldEntryWidget> EntryClass = WorldEntryClass ? WorldEntryClass : TSubclassOf<URafWorldEntryWidget>(URafWorldEntryWidget::StaticClass());
	const UVerticalBoxSlot* const HostSlot = HostButton ? Cast<UVerticalBoxSlot>(HostButton->Slot) : nullptr;

	for (const FRafWorldInfo& World : Worlds)
	{
		URafWorldEntryWidget* const Entry = CreateWidget<URafWorldEntryWidget>(this, EntryClass);
		if (!Entry)
		{
			continue;
		}

		// a plain entry looks like the menu's own buttons
		if (HostButton)
		{
			Entry->CopyLook(*HostButton);
		}

		Entry->SetWorld(World);
		Entry->OnPicked.BindUObject(this, &URafMainMenuWidget::HandleWorldPicked);

		UVerticalBoxSlot* const EntrySlot = Cast<UVerticalBoxSlot>(WorldList->AddChild(Entry));
		if (EntrySlot && HostSlot)
		{
			EntrySlot->SetPadding(HostSlot->GetPadding());
		}
	}

	if (NoWorldsText)
	{
		NoWorldsText->SetVisibility(Worlds.IsEmpty() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void URafMainMenuWidget::HideLoad()
{
	if (LoadPanel)
	{
		LoadPanel->SetVisibility(ESlateVisibility::Collapsed);
	}

	// UI-only input sends keys to the focused widget, so the menu takes focus back for Esc and the buttons
	SetFocus();
}

bool URafMainMenuWidget::IsShowingLoad() const
{
	return LoadPanel && LoadPanel->GetVisibility() != ESlateVisibility::Collapsed && LoadPanel->GetVisibility() != ESlateVisibility::Hidden;
}

URafSessionSubsystem* URafMainMenuWidget::GetSessionSubsystem() const
{
	const UGameInstance* GameInstance = GetGameInstance();
	return GameInstance ? GameInstance->GetSubsystem<URafSessionSubsystem>() : nullptr;
}
