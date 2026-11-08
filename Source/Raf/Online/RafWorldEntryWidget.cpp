#include "RafWorldEntryWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Misc/PackageName.h"

namespace RafWorldEntryPrivate
{
	/** Size of the details line relative to the name's */
	constexpr float DetailsFontScale = 0.7f;

	/** Smallest font size of the details line */
	constexpr int32 MinDetailsFontSize = 8;
}

void URafWorldEntryWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// without a Blueprint the tree is empty, so the entry makes its own: a button holding two lines of text
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		EntryButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("EntryButton"));
		UVerticalBox* const Lines = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Lines"));
		NameText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NameText"));
		DetailsText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DetailsText"));

		Lines->AddChildToVerticalBox(NameText);
		Lines->AddChildToVerticalBox(DetailsText);
		EntryButton->AddChild(Lines);
		WidgetTree->RootWidget = EntryButton;
		bBuiltInCode = true;
	}

	if (EntryButton)
	{
		EntryButton->OnClicked.AddUniqueDynamic(this, &URafWorldEntryWidget::HandleClicked);
	}
}

void URafWorldEntryWidget::SetWorld(const FRafWorldInfo& World)
{
	WorldId = World.WorldId;

	if (NameText)
	{
		NameText->SetText(FText::FromString(World.DisplayName));
	}

	if (DetailsText)
	{
		const int32 Minutes = FMath::FloorToInt32(World.PlayTime / 60.0);
		const FText Played = Minutes >= 60
			? FText::Format(NSLOCTEXT("RafMenu", "PlayedHours", "{0} h {1} min played"), Minutes / 60, Minutes % 60)
			: FText::Format(NSLOCTEXT("RafMenu", "PlayedMinutes", "{0} min played"), Minutes);

		// saved in UTC; AsDateTime shows it in this PC's time
		const FText LastPlayed = FText::AsDateTime(World.LastSaved, EDateTimeStyle::Medium, EDateTimeStyle::Short);
		const FText Map = FText::FromString(FPackageName::GetShortName(World.MapPackage));

		DetailsText->SetText(FText::Format(NSLOCTEXT("RafMenu", "WorldDetails", "{0}, {1}, last played {2}"), Map, Played, LastPlayed));
	}

	OnWorldSet(World);
}

void URafWorldEntryWidget::CopyLook(const UButton& Source)
{
	// a Blueprint entry keeps the look it was given
	if (!bBuiltInCode)
	{
		return;
	}

	EntryButton->SetStyle(Source.GetStyle());
	EntryButton->SetColorAndOpacity(Source.GetColorAndOpacity());
	EntryButton->SetBackgroundColor(Source.GetBackgroundColor());

	if (const UTextBlock* const Label = Cast<UTextBlock>(Source.GetContent()))
	{
		NameText->SetFont(Label->GetFont());
		NameText->SetColorAndOpacity(Label->GetColorAndOpacity());

		FSlateFontInfo DetailsFont = Label->GetFont();
		DetailsFont.Size = FMath::Max(RafWorldEntryPrivate::MinDetailsFontSize, FMath::RoundToInt32(DetailsFont.Size * RafWorldEntryPrivate::DetailsFontScale));
		DetailsText->SetFont(DetailsFont);
		DetailsText->SetColorAndOpacity(Label->GetColorAndOpacity());
	}
}

void URafWorldEntryWidget::HandleClicked()
{
	OnPicked.ExecuteIfBound(WorldId);
}
