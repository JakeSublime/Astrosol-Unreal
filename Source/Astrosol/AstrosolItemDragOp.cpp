#include "AstrosolItemDragOp.h"

void UAstrosolItemDragOp::Dragged_Implementation(const FPointerEvent& PointerEvent)
{
	Super::Dragged_Implementation(PointerEvent);
}

void UAstrosolItemDragOp::Drop_Implementation(const FPointerEvent& PointerEvent)
{
	if (SourceSlot)
	{
		SourceSlot->SetDragIconHidden(false);
	}
	Super::Drop_Implementation(PointerEvent);
}

void UAstrosolItemDragOp::DragCancelled_Implementation(const FPointerEvent& PointerEvent)
{
	if (SourceSlot)
	{
		SourceSlot->SetDragIconHidden(false);
	}
	Super::DragCancelled_Implementation(PointerEvent);
}
