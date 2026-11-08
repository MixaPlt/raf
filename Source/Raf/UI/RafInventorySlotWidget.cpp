#include "RafInventorySlotWidget.h"
#include "RafInventoryComponent.h"
#include "RafInventoryUserComponent.h"
#include "RafItemDefinition.h"
#include "RafItemDragDropOperation.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

void URafInventorySlotWidget::SetSlot(URafInventoryComponent* InInventory, int32 InSlotIndex)
{
	Inventory = InInventory;
	SlotIndex = InSlotIndex;
	Refresh();
}

URafInventoryComponent* URafInventorySlotWidget::GetInventory() const
{
	return Inventory.Get();
}

void URafInventorySlotWidget::Refresh()
{
	const URafInventoryComponent* const Source = Inventory.Get();
	ShowStack(Source ? Source->GetSlot(SlotIndex) : FRafItemStack());
}

void URafInventorySlotWidget::ShowStack(const FRafItemStack& Stack)
{
	ShownStack = Stack;
	const URafItemDefinition* const Item = Stack.IsEmpty() ? nullptr : Stack.Item.Get();

	if (ItemIcon)
	{
		UTexture2D* const Icon = Item ? Item->Icon.Get() : nullptr;
		if (Icon)
		{
			ItemIcon->SetBrushFromTexture(Icon);
		}

		ItemIcon->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	if (CountText)
	{
		// like the old GnomeSim inventory, only items that stack show a count
		const bool bShowCount = Item && (Item->GetMaxStackSize() > 1 || Stack.Count > 1);
		CountText->SetText(bShowCount ? FText::AsNumber(Stack.Count) : FText::GetEmpty());
		CountText->SetVisibility(bShowCount ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	}

	FText ItemToolTipText;
	if (Item)
	{
		ItemToolTipText = Item->Description.IsEmpty()
			? Item->GetDisplayName()
			: FText::Format(NSLOCTEXT("RafUI", "ItemToolTip", "{0}\n{1}"), Item->GetDisplayName(), Item->Description);
	}
	SetToolTipText(ItemToolTipText);

	OnStackShown(Stack);
}

void URafInventorySlotWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// the slot itself takes the clicks and drops, whatever its children are set to
	SetVisibility(ESlateVisibility::Visible);
}

void URafInventorySlotWidget::NativeConstruct()
{
	Super::NativeConstruct();

	SetUnderCursor(false);

	// a drag visual has no inventory and is constructed only once it's on screen, after ShowStack,
	// so re-show its stack instead of reading an empty slot over it
	if (Inventory.IsValid())
	{
		Refresh();
	}
	else
	{
		ShowStack(ShownStack);
	}
}

FReply URafInventorySlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FKey Button = InMouseEvent.GetEffectingButton();
	const bool bLeft = Button == EKeys::LeftMouseButton;
	const bool bRight = Button == EKeys::RightMouseButton;

	if ((!bLeft && !bRight) || ShownStack.IsEmpty() || !Inventory.IsValid())
	{
		return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}

	// Shift+click sends the whole stack to the other side instead of dragging it
	if (bLeft && InMouseEvent.IsShiftDown())
	{
		if (URafInventoryUserComponent* const User = GetInventoryUser())
		{
			User->RequestQuickMoveItem(Inventory.Get(), SlotIndex);
		}

		return FReply::Handled();
	}

	DragButton = Button;
	return FReply::Handled().DetectDrag(TakeWidget(), Button);
}

void URafInventorySlotWidget::NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation)
{
	URafInventoryComponent* const Source = Inventory.Get();
	const FRafItemStack Stack = Source ? Source->GetSlot(SlotIndex) : FRafItemStack();
	if (Stack.IsEmpty())
	{
		return;
	}

	// the right button splits off half, rounded up, like the old GnomeSim inventory
	const int32 DragCount = DragButton == EKeys::RightMouseButton ? (Stack.Count + 1) / 2 : Stack.Count;

	URafItemDragDropOperation* const Operation = NewObject<URafItemDragDropOperation>(this);
	Operation->SourceInventory = Source;
	Operation->SourceSlot = SlotIndex;
	Operation->Count = DragCount;
	Operation->InventoryUser = GetInventoryUser();
	Operation->Pivot = EDragPivot::CenterCenter;

	// the visual is another slot of the same Blueprint showing just what's carried, without the slot's background.
	// Hidden rather than collapsed keeps the visual the slot's size, so the item stays centered on the cursor.
	if (URafInventorySlotWidget* const Visual = CreateWidget<URafInventorySlotWidget>(GetOwningPlayer(), GetClass()))
	{
		Visual->ShowStack(FRafItemStack(Stack.Item, DragCount));
		Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (Visual->SlotBackground)
		{
			Visual->SlotBackground->SetVisibility(ESlateVisibility::Hidden);
		}

		Operation->DefaultDragVisual = Visual;
	}

	// Slate takes the hover off this slot as soon as the cursor leaves it, so the drag keeps its own highlight here.
	// Every drag ends in one of these two: dropped on something that takes it, or dropped elsewhere or cancelled.
	Operation->OnDrop.AddDynamic(this, &URafInventorySlotWidget::OnDragEnded);
	Operation->OnDragCancelled.AddDynamic(this, &URafInventorySlotWidget::OnDragEnded);
	bIsDragSource = true;
	UpdateHighlight();

	OutOperation = Operation;
}

bool URafInventorySlotWidget::NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	SetUnderCursor(false);

	const URafItemDragDropOperation* const Operation = Cast<URafItemDragDropOperation>(InOperation);
	URafInventoryComponent* const Target = Inventory.Get();
	if (!Operation || !Target || !Operation->SourceInventory)
	{
		return Super::NativeOnDrop(InGeometry, InDragDropEvent, InOperation);
	}

	// back where it came from: nothing to do
	if (Operation->SourceInventory == Target && Operation->SourceSlot == SlotIndex)
	{
		return true;
	}

	// a different item only swaps as a whole stack, so don't send a request the server would refuse
	const FRafItemStack SourceStack = Operation->SourceInventory->GetSlot(Operation->SourceSlot);
	const FRafItemStack TargetStack = Target->GetSlot(SlotIndex);
	const bool bPartialSwap = !TargetStack.IsEmpty() && TargetStack.Item != SourceStack.Item && Operation->Count < SourceStack.Count;

	URafInventoryUserComponent* const User = GetInventoryUser();
	if (User && !bPartialSwap)
	{
		User->RequestMoveItem(Operation->SourceInventory, Operation->SourceSlot, Target, SlotIndex, Operation->Count);
	}

	return true;
}

void URafInventorySlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	SetUnderCursor(true);
}

void URafInventorySlotWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	SetUnderCursor(false);
}

void URafInventorySlotWidget::NativeOnDragEnter(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDragEnter(InGeometry, InDragDropEvent, InOperation);
	SetUnderCursor(true);
}

void URafInventorySlotWidget::NativeOnDragLeave(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	Super::NativeOnDragLeave(InDragDropEvent, InOperation);
	SetUnderCursor(false);
}

void URafInventorySlotWidget::OnDragEnded(UDragDropOperation* Operation)
{
	bIsDragSource = false;
	UpdateHighlight();
}

URafInventoryUserComponent* URafInventorySlotWidget::GetInventoryUser() const
{
	const APawn* const Pawn = GetOwningPlayerPawn();
	return Pawn ? Pawn->FindComponentByClass<URafInventoryUserComponent>() : nullptr;
}

void URafInventorySlotWidget::SetUnderCursor(bool bUnderCursor)
{
	bIsUnderCursor = bUnderCursor;
	UpdateHighlight();
}

void URafInventorySlotWidget::UpdateHighlight()
{
	if (HighlightBorder)
	{
		HighlightBorder->SetVisibility(bIsUnderCursor || bIsDragSource ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
