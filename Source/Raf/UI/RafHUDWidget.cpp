#include "RafHUDWidget.h"
#include "RafInventoryScreenComponent.h"
#include "RafItemDragDropOperation.h"
#include "Components/Widget.h"
#include "GameFramework/PlayerController.h"

void URafHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	URafInventoryScreenComponent* const Screen = URafInventoryScreenComponent::FindForController(GetOwningPlayer());
	InventoryScreen = Screen;

	if (Screen)
	{
		Screen->OnInventoryScreenChanged.AddUniqueDynamic(this, &URafHUDWidget::HandleInventoryScreenChanged);
		HandleInventoryScreenChanged(Screen->IsOpen(), Screen->GetContainer());
	}
	else
	{
		// nothing to follow, so the inventory stays hidden
		HandleInventoryScreenChanged(false, nullptr);
	}
}

void URafHUDWidget::NativeDestruct()
{
	if (URafInventoryScreenComponent* const Screen = InventoryScreen.Get())
	{
		Screen->OnInventoryScreenChanged.RemoveDynamic(this, &URafHUDWidget::HandleInventoryScreenChanged);
	}

	InventoryScreen.Reset();

	Super::NativeDestruct();
}

bool URafHUDWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	// drops bubble up here from whatever took the mouse under them, and only the panels and slots do. Drops over the
	// world reach no widget at all, so the drag operation drops those items
	if (Cast<URafItemDragDropOperation>(InOperation))
	{
		return true;
	}

	return Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);
}

void URafHUDWidget::HandleInventoryScreenChanged(bool bIsOpen, URafInventoryComponent* Container)
{
	// Hidden rather than Collapsed keeps each panel's space, so the player panel stays on the left without a container
	if (PlayerInventoryPanel)
	{
		PlayerInventoryPanel->SetVisibility(bIsOpen ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}

	if (ContainerInventoryPanel)
	{
		ContainerInventoryPanel->SetVisibility(bIsOpen && Container ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}

	OnInventoryScreenChanged(bIsOpen, Container);
}
