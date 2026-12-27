#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "AstrosolItemSlotWidget.h"
#include "AstrosolItemDragOp.generated.h"

UCLASS()
class ASTROSOL_API UAstrosolItemDragOp : public UDragDropOperation
{
	GENERATED_BODY()

public:
	EAstrosolSlotKind SourceKind = EAstrosolSlotKind::Backpack;
	int32 SourceIndex = INDEX_NONE;
	EAstrosolItemId ItemId = EAstrosolItemId::None;

	UPROPERTY()
	TObjectPtr<UAstrosolItemSlotWidget> SourceSlot;

	virtual void Dragged_Implementation(const FPointerEvent& PointerEvent) override;
	virtual void Drop_Implementation(const FPointerEvent& PointerEvent) override;
	virtual void DragCancelled_Implementation(const FPointerEvent& PointerEvent) override;
};
