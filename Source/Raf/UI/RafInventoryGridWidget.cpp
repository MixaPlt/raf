#include "RafInventoryGridWidget.h"
#include "RafCharacter.h"
#include "RafInventoryComponent.h"
#include "RafInventoryScreenComponent.h"
#include "RafInventorySlotWidget.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "GameFramework/PlayerController.h"

void URafInventoryGridWidget::SetInventory(URafInventoryComponent* Inventory)
{
	if (Inventory != BoundInventory.Get())
	{
		if (URafInventoryComponent* const OldInventory = BoundInventory.Get())
		{
			OldInventory->OnInventoryChanged.RemoveDynamic(this, &URafInventoryGridWidget::OnInventoryChanged);
		}

		BoundInventory = Inventory;

		if (Inventory)
		{
			Inventory->OnInventoryChanged.AddUniqueDynamic(this, &URafInventoryGridWidget::OnInventoryChanged);
		}
	}

	RebuildSlots();
}

URafInventoryComponent* URafInventoryGridWidget::GetInventory() const
{
	return BoundInventory.Get();
}

void URafInventoryGridWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

#if WITH_EDITORONLY_DATA
	// the designer has no inventory, so lay out empty slots to edit against
	if (IsDesignTime())
	{
		SetSlotWidgetCount(PreviewSlotCount);
		UpdateTitle();
	}
#endif
}

void URafInventoryGridWidget::NativeConstruct()
{
	Super::NativeConstruct();

	APlayerController* const Player = GetOwningPlayer();

	switch (Source)
	{
	case ERafInventoryGridSource::Inventory:
	case ERafInventoryGridSource::Hotbar:
		// the pawn arrives after the HUD on clients and changes on respawn
		if (Player)
		{
			BoundPlayer = Player;
			Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &URafInventoryGridWidget::OnPossessedPawnChanged);
			ShowPawnInventory(Player->GetPawn());
		}
		break;

	case ERafInventoryGridSource::Container:
		if (URafInventoryScreenComponent* const Screen = URafInventoryScreenComponent::FindForController(Player))
		{
			BoundScreen = Screen;
			Screen->OnInventoryScreenChanged.AddUniqueDynamic(this, &URafInventoryGridWidget::OnInventoryScreenChanged);
			SetInventory(Screen->GetContainer());
		}
		break;

	case ERafInventoryGridSource::Manual:
		RebuildSlots();
		break;
	}
}

void URafInventoryGridWidget::NativeDestruct()
{
	if (APlayerController* const Player = BoundPlayer.Get())
	{
		Player->OnPossessedPawnChanged.RemoveDynamic(this, &URafInventoryGridWidget::OnPossessedPawnChanged);
	}

	if (URafInventoryScreenComponent* const Screen = BoundScreen.Get())
	{
		Screen->OnInventoryScreenChanged.RemoveDynamic(this, &URafInventoryGridWidget::OnInventoryScreenChanged);
	}

	if (URafInventoryComponent* const Inventory = BoundInventory.Get())
	{
		Inventory->OnInventoryChanged.RemoveDynamic(this, &URafInventoryGridWidget::OnInventoryChanged);
	}

	BoundPlayer.Reset();
	BoundScreen.Reset();
	BoundInventory.Reset();

	Super::NativeDestruct();
}

void URafInventoryGridWidget::OnPossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	ShowPawnInventory(NewPawn);
}

void URafInventoryGridWidget::OnInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container)
{
	SetInventory(bIsOpen ? Container : nullptr);
}

void URafInventoryGridWidget::OnInventoryChanged(URafInventoryComponent* ChangedInventory)
{
	RebuildSlots();
}

void URafInventoryGridWidget::ShowPawnInventory(APawn* Pawn)
{
	const ARafCharacter* const Character = Cast<ARafCharacter>(Pawn);
	if (!Character)
	{
		SetInventory(nullptr);
		return;
	}

	SetInventory(Source == ERafInventoryGridSource::Hotbar ? Character->GetHotbar() : Character->GetInventory());
}

void URafInventoryGridWidget::RebuildSlots()
{
	// on clients the slot count is 0 until the slots first replicate; OnInventoryChanged fires when they arrive
	URafInventoryComponent* const Inventory = BoundInventory.Get();
	SetSlotWidgetCount(Inventory ? Inventory->GetSlotCount() : 0);

	for (int32 Index = 0; Index < SlotWidgets.Num(); ++Index)
	{
		SlotWidgets[Index]->SetSlot(Inventory, Index);
	}

	UpdateTitle();
}

void URafInventoryGridWidget::SetSlotWidgetCount(int32 Count)
{
	if (!SlotPanel || !SlotWidgetClass)
	{
		return;
	}

	while (SlotWidgets.Num() > Count)
	{
		if (URafInventorySlotWidget* const SlotWidget = SlotWidgets.Pop())
		{
			SlotWidget->RemoveFromParent();
		}
	}

	UUniformGridPanel* const Grid = Cast<UUniformGridPanel>(SlotPanel);
	const int32 RowLength = FMath::Max(1, Columns);

	while (SlotWidgets.Num() < Count)
	{
		URafInventorySlotWidget* const SlotWidget = CreateWidget<URafInventorySlotWidget>(this, SlotWidgetClass);
		if (!SlotWidget)
		{
			return;
		}

		const int32 Index = SlotWidgets.Num();
		if (Grid)
		{
			Grid->AddChildToUniformGrid(SlotWidget, Index / RowLength, Index % RowLength);
		}
		else
		{
			SlotPanel->AddChild(SlotWidget);
		}

		SlotWidgets.Add(SlotWidget);
	}
}

void URafInventoryGridWidget::UpdateTitle()
{
	if (!TitleText)
	{
		return;
	}

	TitleText->SetVisibility(bShowTitle ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	// keep the designer's placeholder text when there's no inventory to name
	if (const URafInventoryComponent* const Inventory = BoundInventory.Get())
	{
		TitleText->SetText(Inventory->GetDisplayName());
	}
	else if (!IsDesignTime())
	{
		TitleText->SetText(FText::GetEmpty());
	}
}
