#include "RafItemDragDropOperation.h"
#include "RafInventoryScreenComponent.h"
#include "RafInventoryUserComponent.h"
#include "GameFramework/Pawn.h"

void URafItemDragDropOperation::DragCancelled_Implementation(const FPointerEvent& PointerEvent)
{
	// slots and the HUD's inventory panels take every drop over them, so one nothing took was let go over
	// the world. A drag also ends this way when the screen closes under it, and that one shouldn't drop anything.
	// Neither should Slate's own cancels (Esc, or the window losing focus), which come with no mouse button
	const bool bLetGo = PointerEvent.GetEffectingButton().IsValid();

	URafInventoryUserComponent* const User = InventoryUser;
	const APawn* const Pawn = User ? Cast<APawn>(User->GetOwner()) : nullptr;
	const URafInventoryScreenComponent* const Screen = Pawn ? URafInventoryScreenComponent::FindForController(Pawn->GetController()) : nullptr;

	if (bLetGo && User && SourceInventory && Screen && Screen->IsOpen())
	{
		User->RequestDropItem(SourceInventory, SourceSlot, Count);
	}

	Super::DragCancelled_Implementation(PointerEvent);
}
