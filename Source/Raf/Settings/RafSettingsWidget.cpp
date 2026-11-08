#include "RafSettingsWidget.h"
#include "RafKeyBindingRowWidget.h"
#include "RafSettingRowWidget.h"
#include "Raf.h"
#include "Components/Button.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameplayTagContainer.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "RafSettings"

namespace RafSettingsWidgetPrivate
{
	TAutoConsoleVariable<bool> CVarSettingsDebug(
		TEXT("raf.Settings.Debug"),
		false,
		TEXT("Prints what the settings screen applies, reverts and rebinds on screen. It always goes to LogRaf."));

	/** Ids of the graphics and look rows */
	enum ESettingId : int32
	{
		WindowMode,
		Resolution,
		VSync,
		FrameRateLimit,
		Brightness,
		FieldOfView,
		QualityPreset,
		RenderScale,
		AntiAliasingMethod,
		MouseSensitivity,
		InvertMouseY,
		GamepadLookSensitivity,
		InvertGamepadY,

		/** The first quality group's row; group N is QualityGroup + N */
		QualityGroup
	};

	/** Window modes in the order the list shows them */
	const EWindowMode::Type WindowModes[] = { EWindowMode::Fullscreen, EWindowMode::WindowedFullscreen, EWindowMode::Windowed };
	constexpr int32 NumWindowModes = UE_ARRAY_COUNT(WindowModes);

	/** Quality groups the graphics tab shows, in order */
	const ERafQualityGroup ShownQualityGroups[] = {
		ERafQualityGroup::ViewDistance,
		ERafQualityGroup::Shadows,
		ERafQualityGroup::GlobalIllumination,
		ERafQualityGroup::Reflections,
		ERafQualityGroup::AntiAliasing,
		ERafQualityGroup::Textures,
		ERafQualityGroup::Effects,
		ERafQualityGroup::PostProcessing,
		ERafQualityGroup::Foliage,
		ERafQualityGroup::Shading
	};

	/** Logs a settings event, and prints it on screen with raf.Settings.Debug */
	void Report(const FString& Message)
	{
		UE_LOG(LogRaf, Log, TEXT("Settings: %s"), *Message);

		if (CVarSettingsDebug.GetValueOnGameThread() && GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, FColor::Cyan, FString::Printf(TEXT("Settings: %s"), *Message));
		}
	}

	FText GetWindowModeLabel(EWindowMode::Type Mode)
	{
		switch (Mode)
		{
		case EWindowMode::Fullscreen:			return LOCTEXT("Fullscreen", "Fullscreen");
		case EWindowMode::WindowedFullscreen:	return LOCTEXT("Borderless", "Borderless");
		default:								return LOCTEXT("Windowed", "Windowed");
		}
	}

	FText GetQualityGroupLabel(ERafQualityGroup Group)
	{
		switch (Group)
		{
		case ERafQualityGroup::ViewDistance:		return LOCTEXT("ViewDistance", "View Distance");
		case ERafQualityGroup::Shadows:				return LOCTEXT("Shadows", "Shadows");
		case ERafQualityGroup::GlobalIllumination:	return LOCTEXT("GlobalIllumination", "Global Illumination");
		case ERafQualityGroup::Reflections:			return LOCTEXT("Reflections", "Reflections");
		case ERafQualityGroup::AntiAliasing:		return LOCTEXT("AntiAliasingQuality", "Anti-Aliasing Quality");
		case ERafQualityGroup::Textures:			return LOCTEXT("Textures", "Textures");
		case ERafQualityGroup::Effects:				return LOCTEXT("Effects", "Effects");
		case ERafQualityGroup::PostProcessing:		return LOCTEXT("PostProcessing", "Post-Processing");
		case ERafQualityGroup::Foliage:				return LOCTEXT("Foliage", "Foliage");
		case ERafQualityGroup::Shading:				return LOCTEXT("Shading", "Shading");
		default:									return LOCTEXT("Landscape", "Landscape");
		}
	}

	FText GetAntiAliasingLabel(EAntiAliasingMethod Method)
	{
		return Method == AAM_None ? LOCTEXT("AntiAliasingOff", "Off") : FText::FromString(GetShortAntiAliasingName(Method));
	}

	/** Labels for levels 0 to Count - 1: Low, Medium, High, Epic, Cinematic */
	TArray<FText> GetQualityLevelLabels(int32 Count)
	{
		TArray<FText> Labels;
		for (int32 Level = 0; Level < Count; ++Level)
		{
			Labels.Add(Scalability::GetScalabilityNameFromQualityLevel(Level));
		}

		return Labels;
	}

	/** Formats a multiplier with two decimals */
	FText FormatSensitivity(float Sensitivity)
	{
		FNumberFormattingOptions Options;
		Options.MinimumFractionalDigits = 2;
		Options.MaximumFractionalDigits = 2;
		return FText::AsNumber(Sensitivity, &Options);
	}

	/** Returns Values sorted, with Value added when it's missing */
	TArray<float> WithValue(const TArray<int32>& Values, float Value)
	{
		TArray<float> Result;
		for (const int32 Each : Values)
		{
			Result.AddUnique(static_cast<float>(Each));
		}

		if (!Result.ContainsByPredicate([Value](float Each) { return FMath::IsNearlyEqual(Each, Value, 1.e-3f); }))
		{
			Result.Add(Value);
		}

		Result.Sort();
		return Result;
	}

	/** Returns the index of the entry nearest Value */
	int32 FindNearest(const TArray<float>& Values, float Value)
	{
		int32 Best = INDEX_NONE;
		for (int32 Index = 0; Index < Values.Num(); ++Index)
		{
			if (Best == INDEX_NONE || FMath::Abs(Values[Index] - Value) < FMath::Abs(Values[Best] - Value))
			{
				Best = Index;
			}
		}

		return Best;
	}
}

void URafSettingsWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

#if WITH_EDITOR
	// the designer has no player or settings, so lay out sample rows to style against
	if (IsDesignTime())
	{
		BuildRows();

		PendingGraphics = FRafGraphicsSettings();
		PendingGraphics.WindowMode = EWindowMode::Windowed;
		PendingGraphics.Resolution = FIntPoint(1920, 1080);
		AppliedGraphics = PendingGraphics;

		KeyBindings.Reset();
		PendingKeys.Reset();

		FRafKeyBindingInfo MoveForward;
		MoveForward.MappingName = TEXT("MoveForward");
		MoveForward.DisplayName = LOCTEXT("SampleMoveForward", "Move Forward");
		MoveForward.Category = LOCTEXT("SampleMovement", "Movement");
		KeyBindings.Add(MoveForward);
		PendingKeys.Add({ MoveForward.MappingName, EPlayerMappableKeySlot::First }, EKeys::W);
		PendingKeys.Add({ MoveForward.MappingName, EPlayerMappableKeySlot::Second }, EKeys::Up);

		FRafKeyBindingInfo Interact;
		Interact.MappingName = TEXT("Interact");
		Interact.DisplayName = LOCTEXT("SampleInteract", "Interact");
		Interact.Category = LOCTEXT("SampleActions", "Actions");
		KeyBindings.Add(Interact);
		PendingKeys.Add({ Interact.MappingName, EPlayerMappableKeySlot::First }, EKeys::E);
		PendingKeys.Add({ Interact.MappingName, EPlayerMappableKeySlot::Second }, EKeys::Invalid);

		AppliedKeys = PendingKeys;
		RebuildKeyRows();
		RefreshRows();
	}
#endif
}

void URafSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// a key selector stops listening when it loses keyboard focus, and this widget takes it then
	SetIsFocusable(true);

	if (GraphicsTabButton)
	{
		GraphicsTabButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleGraphicsTabClicked);
	}

	if (ControlsTabButton)
	{
		ControlsTabButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleControlsTabClicked);
	}

	if (ApplyButton)
	{
		ApplyButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleApplyClicked);
	}

	if (RevertButton)
	{
		RevertButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleRevertClicked);
	}

	if (ResetButton)
	{
		ResetButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleResetClicked);
	}

	if (AutoDetectButton)
	{
		AutoDetectButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleAutoDetectClicked);
	}

	if (LeaveApplyButton)
	{
		LeaveApplyButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleLeaveApplyClicked);
	}

	if (LeaveDiscardButton)
	{
		LeaveDiscardButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleLeaveDiscardClicked);
	}

	if (LeaveCancelButton)
	{
		LeaveCancelButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleLeaveCancelClicked);
	}

	if (DisplayKeepButton)
	{
		DisplayKeepButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleDisplayKeepClicked);
	}

	if (DisplayRevertButton)
	{
		DisplayRevertButton->OnClicked.AddUniqueDynamic(this, &URafSettingsWidget::HandleDisplayRevertClicked);
	}

	BuildRows();
	SetLeavePromptShown(false);
	StopDisplayConfirmation();
	ShowNotice(FText::GetEmpty());
}

void URafSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();

	BeginEditing();
}

void URafSettingsWidget::NativeDestruct()
{
	// no answer counts as Revert, so a window mode the player can't see in doesn't stick
	if (bDisplayPromptShown)
	{
		RevertDisplay();
	}

	StopDisplayConfirmation();
	PendingLeave.Unbind();

	Super::NativeDestruct();
}

void URafSettingsWidget::BeginEditing()
{
	if (bDisplayPromptShown)
	{
		RevertDisplay();
	}

	PendingLeave.Unbind();
	SetLeavePromptShown(false);
	ShowNotice(FText::GetEmpty());

	FindInputSettings();
	LoadAppliedSettings();
	RebuildKeyRows();
	RefreshRows();
	ShowTab(CurrentTab);
}

bool URafSettingsWidget::HasUnappliedChanges() const
{
	return PendingGraphics != AppliedGraphics || PendingLook != AppliedLook || !PendingKeys.OrderIndependentCompareEqual(AppliedKeys);
}

bool URafSettingsWidget::RequestLeave(bool bBack, FSimpleDelegate OnLeave)
{
	EndKeyCapture();

	// leaving or backing out of the display question counts as Revert
	if (bDisplayPromptShown)
	{
		RevertDisplay();

		if (bBack)
		{
			PendingLeave.Unbind();
			return false;
		}
	}

	if (bLeavePromptShown)
	{
		if (bBack)
		{
			// Esc and Back close the question and stay
			SetLeavePromptShown(false);
			PendingLeave.Unbind();
		}
		else
		{
			// another menu button: keep waiting for an answer, now to go there
			PendingLeave = OnLeave;
		}

		return false;
	}

	if (HasUnappliedChanges())
	{
		PendingLeave = OnLeave;
		SetLeavePromptShown(true);
		return false;
	}

	PendingLeave.Unbind();
	return true;
}

void URafSettingsWidget::HandleGraphicsTabClicked()
{
	ShowTab(0);
}

void URafSettingsWidget::HandleControlsTabClicked()
{
	ShowTab(1);
}

void URafSettingsWidget::HandleApplyClicked()
{
	ApplyChanges();
}

void URafSettingsWidget::HandleRevertClicked()
{
	RevertChanges();
}

void URafSettingsWidget::HandleResetClicked()
{
	EndKeyCapture();

	if (CurrentTab == 0)
	{
		const URafGameUserSettings* const Settings = URafGameUserSettings::Get();
		PendingGraphics = Settings ? Settings->GetDefaultGraphicsSettings() : FRafGraphicsSettings();
	}
	else
	{
		PendingLook = FRafLookSettings();

		for (const FRafKeyBindingInfo& Info : KeyBindings)
		{
			PendingKeys.Add({ Info.MappingName, EPlayerMappableKeySlot::First }, Info.DefaultKeys[0]);
			PendingKeys.Add({ Info.MappingName, EPlayerMappableKeySlot::Second }, Info.DefaultKeys[1]);
		}
	}

	ShowNotice(FText::GetEmpty());
	RefreshRows();
}

void URafSettingsWidget::HandleAutoDetectClicked()
{
	if (URafGameUserSettings* const Settings = URafGameUserSettings::Get())
	{
		PendingGraphics = Settings->RunAutoDetect(PendingGraphics);
		RafSettingsWidgetPrivate::Report(FString::Printf(TEXT("auto-detect recommends quality %d, render scale %.0f"), PendingGraphics.GetPresetLevel(), PendingGraphics.RenderScale));
		ShowNotice(AutoDetectNote);
		RefreshRows();
	}
}

void URafSettingsWidget::HandleLeaveApplyClicked()
{
	SetLeavePromptShown(false);
	ApplyChanges();

	// after a display change, the display question decides when to leave
	if (!bDisplayPromptShown)
	{
		FinishPendingLeave();
	}
}

void URafSettingsWidget::HandleLeaveDiscardClicked()
{
	SetLeavePromptShown(false);
	RevertChanges();
	FinishPendingLeave();
}

void URafSettingsWidget::HandleLeaveCancelClicked()
{
	SetLeavePromptShown(false);
	PendingLeave.Unbind();
}

void URafSettingsWidget::HandleDisplayKeepClicked()
{
	KeepDisplay();
	FinishPendingLeave();
}

void URafSettingsWidget::HandleDisplayRevertClicked()
{
	RevertDisplay();
	FinishPendingLeave();
}

void URafSettingsWidget::TickDisplayConfirmation()
{
	--DisplaySecondsLeft;

	if (DisplaySecondsLeft <= 0)
	{
		RevertDisplay();
		FinishPendingLeave();
		return;
	}

	if (DisplayPromptText)
	{
		DisplayPromptText->SetText(FText::FormatNamed(DisplayConfirmFormat, TEXT("Seconds"), FText::AsNumber(DisplaySecondsLeft)));
	}
}

void URafSettingsWidget::HandleRowValueChanged(URafSettingRowWidget* Row, float Value)
{
	using namespace RafSettingsWidgetPrivate;

	if (!Row)
	{
		return;
	}

	const int32 Index = FMath::RoundToInt(Value);

	switch (Row->SettingId)
	{
	case WindowMode:
		if (Index >= 0 && Index < NumWindowModes && WindowModes[Index] != PendingGraphics.WindowMode)
		{
			PendingGraphics.WindowMode = WindowModes[Index];
			PendingGraphics.Resolution = PickResolutionFor(PendingGraphics.WindowMode, PendingGraphics.Resolution);
		}
		break;

	case Resolution:
		if (ShownResolutions.IsValidIndex(Index))
		{
			PendingGraphics.Resolution = ShownResolutions[Index];
		}
		break;

	case VSync:
		PendingGraphics.bVSync = Value > 0.5f;
		break;

	case FrameRateLimit:
		if (ShownFrameRateLimits.IsValidIndex(Index))
		{
			PendingGraphics.FrameRateLimit = ShownFrameRateLimits[Index];
		}
		break;

	case Brightness:
		PendingGraphics.DisplayGamma = GammaFromBrightness(Value);
		break;

	case FieldOfView:
		PendingGraphics.FieldOfView = FMath::Clamp(Value, MinFieldOfView, MaxFieldOfView);
		break;

	case QualityPreset:
		// the last entry may be "Custom", which only describes a mix
		if (Index >= 0 && Index < URafGameUserSettings::GetQualityLevelCount(ERafQualityGroup::ViewDistance))
		{
			PendingGraphics.SetPresetLevel(Index);
		}
		break;

	case RenderScale:
		if (ShownRenderScales.IsValidIndex(Index))
		{
			PendingGraphics.RenderScale = ShownRenderScales[Index];
		}
		break;

	case AntiAliasingMethod:
		if (ShownAntiAliasingMethods.IsValidIndex(Index))
		{
			PendingGraphics.AntiAliasingMethod = ShownAntiAliasingMethods[Index];
		}
		break;

	case MouseSensitivity:
		PendingLook.MouseSensitivity = FMath::Clamp(Value, MinLookSensitivity, MaxLookSensitivity);
		break;

	case InvertMouseY:
		PendingLook.bInvertMouseY = Value > 0.5f;
		break;

	case GamepadLookSensitivity:
		PendingLook.GamepadLookSensitivity = FMath::Clamp(Value, MinLookSensitivity, MaxLookSensitivity);
		break;

	case InvertGamepadY:
		PendingLook.bInvertGamepadY = Value > 0.5f;
		break;

	default:
	{
		const int32 Group = Row->SettingId - QualityGroup;
		if (PendingGraphics.QualityLevels.IsValidIndex(Group) && Index >= 0)
		{
			PendingGraphics.QualityLevels[Group] = Index;
		}
		break;
	}
	}

	RefreshRows();
}

void URafSettingsWidget::HandleKeyChosen(URafKeyBindingRowWidget* Row, EPlayerMappableKeySlot KeySlot, const FKey& Key)
{
	if (!Row)
	{
		return;
	}

	// Esc stays the menu key, and the selectors already refuse gamepad keys
	if (Key == EKeys::Escape || Key.IsGamepadKey() || Key.IsTouch())
	{
		RefreshRows();
		return;
	}

	const FRafKeySlot Target{ Row->GetMappingName(), KeySlot };
	FText Notice;

	// a key does one thing: take it from wherever else it's bound
	if (Key.IsValid())
	{
		for (TPair<FRafKeySlot, FKey>& Pair : PendingKeys)
		{
			if (Pair.Key == Target || Pair.Value != Key)
			{
				continue;
			}

			Pair.Value = EKeys::Invalid;

			if (Pair.Key.MappingName != Target.MappingName)
			{
				Notice = FText::FormatNamed(KeyUnboundFormat, TEXT("Key"), Key.GetDisplayName(), TEXT("Action"), GetKeyBindingName(Pair.Key.MappingName));
			}
		}
	}

	PendingKeys.Add(Target, Key);

	RafSettingsWidgetPrivate::Report(FString::Printf(TEXT("%s slot %d set to %s (not applied yet)"),
		*Target.MappingName.ToString(), static_cast<int32>(KeySlot) + 1, Key.IsValid() ? *Key.ToString() : TEXT("nothing")));

	ShowNotice(Notice);
	RefreshRows();
}

void URafSettingsWidget::BuildRows()
{
	using namespace RafSettingsWidgetPrivate;

	SettingRows.Reset();
	KeyRows.Reset();
	KeyRowWidgets.Reset();

	if (GraphicsList)
	{
		GraphicsList->ClearChildren();
	}

	if (ControlsList)
	{
		ControlsList->ClearChildren();
	}

	if (!SettingRowClass)
	{
		if (!IsDesignTime())
		{
			UE_LOG(LogRaf, Warning, TEXT("%s has no Setting Row Class, so the settings screen shows no settings."), *GetName());
		}
		return;
	}

	auto AddOptions = [this](UPanelWidget* Panel, int32 Id, const FText& Label)
	{
		if (URafSettingRowWidget* const Row = AddRow(Panel, SettingRowClass, Id))
		{
			Row->SetupOptions(Label);
		}
	};

	auto AddSlider = [this](UPanelWidget* Panel, int32 Id, const FText& Label, float Min, float Max, float Step)
	{
		if (URafSettingRowWidget* const Row = AddRow(Panel, SettingRowClass, Id))
		{
			Row->SetupSlider(Label, Min, Max, Step);
		}
	};

	auto AddToggle = [this](UPanelWidget* Panel, int32 Id, const FText& Label)
	{
		if (URafSettingRowWidget* const Row = AddRow(Panel, SettingRowClass, Id))
		{
			Row->SetupToggle(Label);
		}
	};

	// graphics tab
	AddHeader(GraphicsList, LOCTEXT("DisplayHeader", "Display"));
	AddOptions(GraphicsList, WindowMode, LOCTEXT("WindowMode", "Window Mode"));
	AddOptions(GraphicsList, Resolution, LOCTEXT("Resolution", "Resolution"));
	AddToggle(GraphicsList, VSync, LOCTEXT("VSync", "VSync"));
	AddOptions(GraphicsList, FrameRateLimit, LOCTEXT("FrameRateLimit", "Frame Rate Limit"));
	AddSlider(GraphicsList, Brightness, LOCTEXT("Brightness", "Brightness"), 0.f, 100.f, 1.f);
	AddSlider(GraphicsList, FieldOfView, LOCTEXT("FieldOfView", "Field of View"), MinFieldOfView, MaxFieldOfView, 1.f);

	AddHeader(GraphicsList, LOCTEXT("QualityHeader", "Quality"));
	AddOptions(GraphicsList, QualityPreset, LOCTEXT("QualityPreset", "Quality Preset"));
	AddOptions(GraphicsList, RenderScale, LOCTEXT("RenderScale", "Render Scale"));
	AddOptions(GraphicsList, AntiAliasingMethod, LOCTEXT("AntiAliasing", "Anti-Aliasing"));

	for (const ERafQualityGroup Group : ShownQualityGroups)
	{
		AddOptions(GraphicsList, QualityGroup + static_cast<int32>(Group), GetQualityGroupLabel(Group));
	}

	// controls tab; the key binding rows follow, from the player's key profile
	AddHeader(ControlsList, LOCTEXT("MouseHeader", "Mouse"));
	AddSlider(ControlsList, MouseSensitivity, LOCTEXT("MouseSensitivity", "Sensitivity"), MinLookSensitivity, MaxLookSensitivity, 0.05f);
	AddToggle(ControlsList, InvertMouseY, LOCTEXT("InvertMouseY", "Invert Y"));

	AddHeader(ControlsList, LOCTEXT("GamepadHeader", "Gamepad"));
	AddSlider(ControlsList, GamepadLookSensitivity, LOCTEXT("GamepadLookSensitivity", "Look Sensitivity"), MinLookSensitivity, MaxLookSensitivity, 0.05f);
	AddToggle(ControlsList, InvertGamepadY, LOCTEXT("InvertGamepadY", "Invert Y"));
}

URafSettingRowWidget* URafSettingsWidget::AddRow(UPanelWidget* Panel, TSubclassOf<URafSettingRowWidget> RowClass, int32 SettingId)
{
	if (!Panel || !RowClass)
	{
		return nullptr;
	}

	URafSettingRowWidget* const Row = CreateWidget<URafSettingRowWidget>(this, RowClass);
	if (!Row)
	{
		return nullptr;
	}

	Row->SettingId = SettingId;
	Row->OnValueChanged.BindUObject(this, &URafSettingsWidget::HandleRowValueChanged);
	Panel->AddChild(Row);
	SettingRows.Add(Row);
	return Row;
}

UUserWidget* URafSettingsWidget::AddHeader(UPanelWidget* Panel, const FText& Title)
{
	if (!Panel || !HeaderRowClass)
	{
		return nullptr;
	}

	URafSettingRowWidget* const Header = CreateWidget<URafSettingRowWidget>(this, HeaderRowClass);
	if (Header)
	{
		Header->SetupHeader(Title);
		Panel->AddChild(Header);
	}

	return Header;
}

void URafSettingsWidget::RebuildKeyRows()
{
	for (UUserWidget* const Widget : KeyRowWidgets)
	{
		if (Widget)
		{
			Widget->RemoveFromParent();
		}
	}

	KeyRowWidgets.Reset();
	KeyRows.Reset();

	if (!ControlsList || !KeyBindingRowClass)
	{
		return;
	}

	bool bFirstRow = true;
	FText Category;

	for (const FRafKeyBindingInfo& Info : KeyBindings)
	{
		const FText RowCategory = Info.Category.IsEmpty() ? LOCTEXT("KeyBindingsHeader", "Key Bindings") : Info.Category;
		if (bFirstRow || !RowCategory.EqualTo(Category))
		{
			if (UUserWidget* const Header = AddHeader(ControlsList, RowCategory))
			{
				KeyRowWidgets.Add(Header);
			}

			Category = RowCategory;
			bFirstRow = false;
		}

		URafKeyBindingRowWidget* const Row = CreateWidget<URafKeyBindingRowWidget>(this, KeyBindingRowClass);
		if (!Row)
		{
			continue;
		}

		Row->Setup(Info.MappingName, Info.DisplayName);
		Row->OnKeyChosen.BindUObject(this, &URafSettingsWidget::HandleKeyChosen);
		ControlsList->AddChild(Row);
		KeyRows.Add(Row);
		KeyRowWidgets.Add(Row);
	}
}

void URafSettingsWidget::FindInputSettings()
{
	const ULocalPlayer* const LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* const Subsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	InputSettings = Subsystem ? Subsystem->GetUserSettings() : nullptr;

	if (!InputSettings.IsValid())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: the local player has no Enhanced Input user settings, so controls can't be changed."), *GetName());
	}
	else if (!InputSettings->IsA<URafInputUserSettings>())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: the player's input settings are a %s, not RafInputUserSettings, so look settings can't be changed. Check UserSettingsClass in Config/DefaultInput.ini."),
			*GetName(), *GetNameSafe(InputSettings->GetClass()));
	}
}

void URafSettingsWidget::LoadAppliedSettings()
{
	const URafGameUserSettings* const GraphicsSettings = URafGameUserSettings::Get();
	if (!GraphicsSettings)
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: the engine's game user settings aren't RafGameUserSettings, so graphics can't be changed. Check GameUserSettingsClassName in Config/DefaultEngine.ini."), *GetName());
	}

	AppliedGraphics = GraphicsSettings ? GraphicsSettings->GetGraphicsSettings() : FRafGraphicsSettings();

	const URafInputUserSettings* const LookSettings = Cast<URafInputUserSettings>(InputSettings.Get());
	AppliedLook = LookSettings ? LookSettings->GetLookSettings() : FRafLookSettings();

	LoadKeyBindings();

	PendingGraphics = AppliedGraphics;
	PendingLook = AppliedLook;
	PendingKeys = AppliedKeys;
}

void URafSettingsWidget::LoadKeyBindings()
{
	AppliedKeys.Reset();
	KeyBindings.Reset();

	const UEnhancedInputUserSettings* const Settings = InputSettings.Get();
	const UEnhancedPlayerMappableKeyProfile* const Profile = Settings ? Settings->GetActiveKeyProfile() : nullptr;
	if (!Profile)
	{
		return;
	}

	for (const TPair<FName, FKeyMappingRow>& MappingRow : Profile->GetPlayerMappingRows())
	{
		FRafKeyBindingInfo Info;
		Info.MappingName = MappingRow.Key;
		Info.DefaultKeys[0] = EKeys::Invalid;
		Info.DefaultKeys[1] = EKeys::Invalid;
		bool bHasKeyboardSlot = false;

		for (const FPlayerKeyMapping& Mapping : MappingRow.Value.Mappings)
		{
			const EPlayerMappableKeySlot KeySlot = Mapping.GetSlot();
			const bool bShownSlot = KeySlot == EPlayerMappableKeySlot::First || KeySlot == EPlayerMappableKeySlot::Second;

			// the screen edits keyboard and mouse keys; gamepad bindings stay as the mapping context has them
			if (!bShownSlot || Mapping.GetDefaultKey().IsGamepadKey() || Mapping.GetCurrentKey().IsGamepadKey())
			{
				continue;
			}

			AppliedKeys.Add({ MappingRow.Key, KeySlot }, Mapping.GetCurrentKey());
			Info.DefaultKeys[KeySlot == EPlayerMappableKeySlot::First ? 0 : 1] = Mapping.GetDefaultKey();

			if (Info.DisplayName.IsEmpty())
			{
				Info.DisplayName = Mapping.GetDisplayName();
				Info.Category = Mapping.GetDisplayCategory();
			}

			bHasKeyboardSlot = true;
		}

		if (!bHasKeyboardSlot)
		{
			continue;
		}

		if (Info.DisplayName.IsEmpty())
		{
			Info.DisplayName = FText::FromName(MappingRow.Key);
		}

		// both slots exist on the screen, so an empty second slot can take a key
		for (const EPlayerMappableKeySlot KeySlot : { EPlayerMappableKeySlot::First, EPlayerMappableKeySlot::Second })
		{
			if (!AppliedKeys.Contains({ MappingRow.Key, KeySlot }))
			{
				AppliedKeys.Add({ MappingRow.Key, KeySlot }, EKeys::Invalid);
			}
		}

		KeyBindings.Add(MoveTemp(Info));
	}

	KeyBindings.Sort([this](const FRafKeyBindingInfo& A, const FRafKeyBindingInfo& B)
	{
		const int32 OrderA = KeyBindingOrder.IndexOfByKey(A.MappingName);
		const int32 OrderB = KeyBindingOrder.IndexOfByKey(B.MappingName);
		if (OrderA != OrderB)
		{
			// listed names first, in the listed order
			return OrderA == INDEX_NONE ? false : (OrderB == INDEX_NONE ? true : OrderA < OrderB);
		}

		return A.MappingName.LexicalLess(B.MappingName);
	});

	if (KeyBindings.IsEmpty())
	{
		UE_LOG(LogRaf, Warning, TEXT("%s: no rebindable keys. Mappings need Player Mappable Key Settings, and their mapping context must be registered with the user settings (DefaultMappingContexts in Config/DefaultInput.ini)."), *GetName());
	}
}

void URafSettingsWidget::RefreshRows()
{
	for (URafSettingRowWidget* const Row : SettingRows)
	{
		RefreshRow(Row);
	}

	for (URafKeyBindingRowWidget* const Row : KeyRows)
	{
		if (!Row)
		{
			continue;
		}

		const FKey* const FirstKey = PendingKeys.Find({ Row->GetMappingName(), EPlayerMappableKeySlot::First });
		const FKey* const SecondKey = PendingKeys.Find({ Row->GetMappingName(), EPlayerMappableKeySlot::Second });
		Row->ShowKeys(FirstKey ? *FirstKey : EKeys::Invalid, SecondKey ? *SecondKey : EKeys::Invalid);
	}

	const bool bHasChanges = HasUnappliedChanges();

	if (ApplyButton)
	{
		ApplyButton->SetIsEnabled(bHasChanges);
	}

	if (RevertButton)
	{
		RevertButton->SetIsEnabled(bHasChanges);
	}
}

void URafSettingsWidget::RefreshRow(URafSettingRowWidget* Row)
{
	using namespace RafSettingsWidgetPrivate;

	if (!Row)
	{
		return;
	}

	switch (Row->SettingId)
	{
	case WindowMode:
	{
		TArray<FText> Options;
		int32 Selected = 0;
		for (int32 Index = 0; Index < NumWindowModes; ++Index)
		{
			Options.Add(GetWindowModeLabel(WindowModes[Index]));
			Selected = WindowModes[Index] == PendingGraphics.WindowMode ? Index : Selected;
		}

		Row->ShowOptions(Options, Selected);
		break;
	}

	case Resolution:
	{
		ShownResolutions = GetResolutionOptions(PendingGraphics.WindowMode, PendingGraphics.Resolution);

		TArray<FText> Options;
		for (const FIntPoint& Size : ShownResolutions)
		{
			Options.Add(FText::FromString(FString::Printf(TEXT("%d × %d"), Size.X, Size.Y)));
		}

		Row->ShowOptions(Options, ShownResolutions.IndexOfByKey(PendingGraphics.Resolution));

		// borderless always covers the desktop
		Row->SetControlEnabled(PendingGraphics.WindowMode != EWindowMode::WindowedFullscreen);
		break;
	}

	case VSync:
		Row->ShowToggle(PendingGraphics.bVSync);
		break;

	case FrameRateLimit:
	{
		ShownFrameRateLimits = WithValue(FrameRateLimits, PendingGraphics.FrameRateLimit);

		TArray<FText> Options;
		for (const float Limit : ShownFrameRateLimits)
		{
			Options.Add(Limit <= 0.f ? LOCTEXT("Unlimited", "Unlimited") : FText::AsNumber(FMath::RoundToInt(Limit)));
		}

		Row->ShowOptions(Options, FindNearest(ShownFrameRateLimits, PendingGraphics.FrameRateLimit));
		break;
	}

	case Brightness:
	{
		const float Value = BrightnessFromGamma(PendingGraphics.DisplayGamma);
		Row->ShowSliderValue(Value, FText::AsNumber(FMath::RoundToInt(Value)));
		break;
	}

	case FieldOfView:
		Row->ShowSliderValue(PendingGraphics.FieldOfView,
			FText::Format(LOCTEXT("DegreesFormat", "{0}°"), FText::AsNumber(FMath::RoundToInt(PendingGraphics.FieldOfView))));
		break;

	case QualityPreset:
	{
		TArray<FText> Options = GetQualityLevelLabels(URafGameUserSettings::GetQualityLevelCount(ERafQualityGroup::ViewDistance));
		int32 Selected = PendingGraphics.GetPresetLevel();
		if (!Options.IsValidIndex(Selected))
		{
			Options.Add(LOCTEXT("Custom", "Custom"));
			Selected = Options.Num() - 1;
		}

		Row->ShowOptions(Options, Selected);
		break;
	}

	case RenderScale:
	{
		ShownRenderScales = WithValue(RenderScales, PendingGraphics.RenderScale);

		TArray<FText> Options;
		for (const float Scale : ShownRenderScales)
		{
			Options.Add(Scale <= 0.f ? LOCTEXT("RenderScaleAuto", "Auto") : FText::Format(LOCTEXT("PercentFormat", "{0}%"), FText::AsNumber(FMath::RoundToInt(Scale))));
		}

		Row->ShowOptions(Options, FindNearest(ShownRenderScales, PendingGraphics.RenderScale));
		break;
	}

	case AntiAliasingMethod:
	{
		ShownAntiAliasingMethods.Reset();
		for (const TEnumAsByte<EAntiAliasingMethod> Method : AntiAliasingMethods)
		{
			ShownAntiAliasingMethods.AddUnique(Method.GetValue());
		}

		ShownAntiAliasingMethods.AddUnique(PendingGraphics.AntiAliasingMethod.GetValue());

		TArray<FText> Options;
		for (const EAntiAliasingMethod Method : ShownAntiAliasingMethods)
		{
			Options.Add(GetAntiAliasingLabel(Method));
		}

		Row->ShowOptions(Options, ShownAntiAliasingMethods.IndexOfByKey(PendingGraphics.AntiAliasingMethod.GetValue()));
		break;
	}

	case MouseSensitivity:
		Row->ShowSliderValue(PendingLook.MouseSensitivity, FormatSensitivity(PendingLook.MouseSensitivity));
		break;

	case InvertMouseY:
		Row->ShowToggle(PendingLook.bInvertMouseY);
		break;

	case GamepadLookSensitivity:
		Row->ShowSliderValue(PendingLook.GamepadLookSensitivity, FormatSensitivity(PendingLook.GamepadLookSensitivity));
		break;

	case InvertGamepadY:
		Row->ShowToggle(PendingLook.bInvertGamepadY);
		break;

	default:
	{
		const int32 Group = Row->SettingId - QualityGroup;
		if (PendingGraphics.QualityLevels.IsValidIndex(Group))
		{
			const TArray<FText> Options = GetQualityLevelLabels(URafGameUserSettings::GetQualityLevelCount(static_cast<ERafQualityGroup>(Group)));
			Row->ShowOptions(Options, FMath::Clamp(PendingGraphics.QualityLevels[Group], 0, Options.Num() - 1));
		}
		break;
	}
	}
}

void URafSettingsWidget::ApplyChanges()
{
	EndKeyCapture();

	const bool bGraphicsChanged = PendingGraphics != AppliedGraphics;
	const bool bDisplayChanged = PendingGraphics.WindowMode != AppliedGraphics.WindowMode || PendingGraphics.Resolution != AppliedGraphics.Resolution;
	const bool bLookChanged = PendingLook != AppliedLook;
	const bool bKeysChanged = !PendingKeys.OrderIndependentCompareEqual(AppliedKeys);

	if (bGraphicsChanged)
	{
		if (URafGameUserSettings* const Settings = URafGameUserSettings::Get())
		{
			// marks what's on screen now as confirmed, so the display question can go back to it
			Settings->ConfirmVideoMode();
			Settings->SetGraphicsSettings(PendingGraphics);
			Settings->ApplyAndSave();

			RafSettingsWidgetPrivate::Report(FString::Printf(TEXT("applied graphics: %s %dx%d, vsync %d, fps limit %.0f, quality %d, render scale %.0f, AA %s, FOV %.0f, gamma %.2f"),
				*RafSettingsWidgetPrivate::GetWindowModeLabel(PendingGraphics.WindowMode).ToString(), PendingGraphics.Resolution.X, PendingGraphics.Resolution.Y,
				PendingGraphics.bVSync ? 1 : 0, PendingGraphics.FrameRateLimit, PendingGraphics.GetPresetLevel(), PendingGraphics.RenderScale,
				GetShortAntiAliasingName(PendingGraphics.AntiAliasingMethod), PendingGraphics.FieldOfView, PendingGraphics.DisplayGamma));
		}
	}

	UEnhancedInputUserSettings* const Settings = InputSettings.Get();
	if (Settings && (bLookChanged || bKeysChanged))
	{
		if (URafInputUserSettings* const LookSettings = Cast<URafInputUserSettings>(Settings))
		{
			LookSettings->SetLookSettings(PendingLook);
		}

		for (const TPair<FRafKeySlot, FKey>& Pair : PendingKeys)
		{
			const FKey* const AppliedKey = AppliedKeys.Find(Pair.Key);
			if (AppliedKey && *AppliedKey == Pair.Value)
			{
				continue;
			}

			FMapPlayerKeyArgs Args;
			Args.MappingName = Pair.Key.MappingName;
			Args.Slot = Pair.Key.Slot;
			Args.NewKey = Pair.Value;
			Args.bCreateMatchingSlotIfNeeded = true;

			// deferred broadcasts need a world, which the settings object doesn't have; each broadcast only requests a rebuild
			Args.bDeferOnSettingsChangedBroadcast = false;

			FGameplayTagContainer FailureReason;
			Settings->MapPlayerKey(Args, FailureReason);

			if (!FailureReason.IsEmpty())
			{
				UE_LOG(LogRaf, Warning, TEXT("Settings: couldn't bind %s to %s slot %d: %s"),
					*Pair.Value.ToString(), *Pair.Key.MappingName.ToString(), static_cast<int32>(Pair.Key.Slot) + 1, *FailureReason.ToStringSimple());
			}
			else
			{
				RafSettingsWidgetPrivate::Report(FString::Printf(TEXT("bound %s slot %d to %s"),
					*Pair.Key.MappingName.ToString(), static_cast<int32>(Pair.Key.Slot) + 1, Pair.Value.IsValid() ? *Pair.Value.ToString() : TEXT("nothing")));
			}
		}

		Settings->ApplySettings();
		Settings->AsyncSaveSettings();

		RafSettingsWidgetPrivate::Report(FString::Printf(TEXT("applied controls: mouse %.2f%s, gamepad %.2f%s"),
			PendingLook.MouseSensitivity, PendingLook.bInvertMouseY ? TEXT(" inverted") : TEXT(""),
			PendingLook.GamepadLookSensitivity, PendingLook.bInvertGamepadY ? TEXT(" inverted") : TEXT("")));
	}

	// read back what the settings objects hold, so the screen shows exactly what applied
	LoadAppliedSettings();
	RefreshRows();
	ShowNotice(FText::GetEmpty());

	if (bDisplayChanged)
	{
		if (GIsEditor)
		{
			ShowNotice(EditorDisplayNote);
		}
		else
		{
			StartDisplayConfirmation();
		}
	}

	OnSettingsApplied();
}

void URafSettingsWidget::RevertChanges()
{
	EndKeyCapture();

	PendingGraphics = AppliedGraphics;
	PendingLook = AppliedLook;
	PendingKeys = AppliedKeys;

	ShowNotice(FText::GetEmpty());
	RefreshRows();
}

void URafSettingsWidget::ShowTab(int32 TabIndex)
{
	EndKeyCapture();

	CurrentTab = FMath::Clamp(TabIndex, 0, 1);

	if (TabSwitcher)
	{
		TabSwitcher->SetActiveWidgetIndex(CurrentTab);
	}

	// the shown tab's button is the one that can't be clicked
	if (GraphicsTabButton)
	{
		GraphicsTabButton->SetIsEnabled(CurrentTab != 0);
	}

	if (ControlsTabButton)
	{
		ControlsTabButton->SetIsEnabled(CurrentTab != 1);
	}

	if (AutoDetectButton)
	{
		AutoDetectButton->SetVisibility(CurrentTab == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	OnTabChanged(CurrentTab);
}

void URafSettingsWidget::SetLeavePromptShown(bool bShown)
{
	bLeavePromptShown = bShown;

	if (LeavePrompt)
	{
		LeavePrompt->SetVisibility(bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void URafSettingsWidget::StartDisplayConfirmation()
{
	DisplaySecondsLeft = FMath::Max(1, FMath::CeilToInt(DisplayConfirmSeconds));
	bDisplayPromptShown = true;

	if (DisplayPrompt)
	{
		DisplayPrompt->SetVisibility(ESlateVisibility::Visible);
	}

	if (DisplayPromptText)
	{
		DisplayPromptText->SetText(FText::FormatNamed(DisplayConfirmFormat, TEXT("Seconds"), FText::AsNumber(DisplaySecondsLeft)));
	}

	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().SetTimer(DisplayConfirmTimer, this, &URafSettingsWidget::TickDisplayConfirmation, 1.f, true);
	}
}

void URafSettingsWidget::KeepDisplay()
{
	StopDisplayConfirmation();

	if (URafGameUserSettings* const Settings = URafGameUserSettings::Get())
	{
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
	}

	RafSettingsWidgetPrivate::Report(TEXT("kept the new window mode and resolution"));
}

void URafSettingsWidget::RevertDisplay()
{
	StopDisplayConfirmation();

	if (URafGameUserSettings* const Settings = URafGameUserSettings::Get())
	{
		Settings->RevertVideoMode();
		Settings->ApplyResolutionSettings(false);
		Settings->SaveSettings();

		// only the window mode and resolution go back; other unapplied edits stay
		const FRafGraphicsSettings Reverted = Settings->GetGraphicsSettings();
		AppliedGraphics.WindowMode = PendingGraphics.WindowMode = Reverted.WindowMode;
		AppliedGraphics.Resolution = PendingGraphics.Resolution = Reverted.Resolution;
	}

	RafSettingsWidgetPrivate::Report(TEXT("reverted the window mode and resolution"));
	RefreshRows();
}

void URafSettingsWidget::StopDisplayConfirmation()
{
	if (const UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DisplayConfirmTimer);
	}

	bDisplayPromptShown = false;

	if (DisplayPrompt)
	{
		DisplayPrompt->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void URafSettingsWidget::FinishPendingLeave()
{
	if (PendingLeave.IsBound())
	{
		const FSimpleDelegate Leave = PendingLeave;
		PendingLeave.Unbind();
		Leave.Execute();
	}
}

void URafSettingsWidget::EndKeyCapture()
{
	for (const URafKeyBindingRowWidget* const Row : KeyRows)
	{
		if (Row && Row->IsSelectingKey())
		{
			// a key selector stops listening when it loses keyboard focus
			SetFocus();
			return;
		}
	}
}

void URafSettingsWidget::ShowNotice(const FText& Note)
{
	if (NoticeText)
	{
		NoticeText->SetText(Note);
		NoticeText->SetVisibility(Note.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
}

TArray<FIntPoint> URafSettingsWidget::GetResolutionOptions(EWindowMode::Type Mode, FIntPoint Current) const
{
	TArray<FIntPoint> Options;

	if (Mode == EWindowMode::WindowedFullscreen)
	{
		if (const URafGameUserSettings* const Settings = URafGameUserSettings::Get())
		{
			Options.Add(Settings->GetDesktopResolution());
		}
	}
	else if (Mode == EWindowMode::Fullscreen)
	{
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Options);
	}
	else
	{
		UKismetSystemLibrary::GetConvenientWindowedResolutions(Options);
	}

	if (Current.X > 0 && Current.Y > 0)
	{
		Options.AddUnique(Current);
	}

	Options.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	return Options;
}

FIntPoint URafSettingsWidget::PickResolutionFor(EWindowMode::Type Mode, FIntPoint Current) const
{
	const URafGameUserSettings* const Settings = URafGameUserSettings::Get();
	const FIntPoint Desktop = Settings ? Settings->GetDesktopResolution() : Current;

	if (Mode == EWindowMode::WindowedFullscreen)
	{
		return Desktop;
	}

	TArray<FIntPoint> Supported;
	if (Mode == EWindowMode::Fullscreen)
	{
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported);
	}
	else
	{
		UKismetSystemLibrary::GetConvenientWindowedResolutions(Supported);
	}

	if (Supported.Contains(Current))
	{
		return Current;
	}

	if (Mode == EWindowMode::Fullscreen && Supported.Contains(Desktop))
	{
		return Desktop;
	}

	if (Supported.Num() > 0)
	{
		// the biggest that fits: a window just inside the desktop, or the screen's largest mode
		Supported.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		return Supported.Last();
	}

	return Current;
}

float URafSettingsWidget::BrightnessFromGamma(float Gamma) const
{
	const float Range = MaxBrightnessGamma - MinBrightnessGamma;
	return Range > KINDA_SMALL_NUMBER ? FMath::Clamp((Gamma - MinBrightnessGamma) / Range * 100.f, 0.f, 100.f) : 50.f;
}

float URafSettingsWidget::GammaFromBrightness(float Brightness) const
{
	return FMath::Lerp(MinBrightnessGamma, MaxBrightnessGamma, FMath::Clamp(Brightness, 0.f, 100.f) / 100.f);
}

FText URafSettingsWidget::GetKeyBindingName(FName MappingName) const
{
	const FRafKeyBindingInfo* const Info = KeyBindings.FindByPredicate([MappingName](const FRafKeyBindingInfo& Each) { return Each.MappingName == MappingName; });
	return Info ? Info->DisplayName : FText::FromName(MappingName);
}

#undef LOCTEXT_NAMESPACE
