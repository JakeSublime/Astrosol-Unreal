#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolItemSlotWidget.generated.h"

class UAstrosolInventoryWidget;
class UBorder;
class UImage;
class UOverlay;
class UTextBlock;

UENUM()
enum class EAstrosolSlotKind : uint8
{
	Backpack,
	Equipment,
	Hotbar
};

/**
 * One inventory, equipment, or hotbar cell. Left drag moves a stack.
 * Right-click on a usable backpack stack opens the action menu.
 */
UCLASS()
class ASTROSOL_API UAstrosolItemSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetupSlot(UAstrosolInventoryWidget* InOwner, EAstrosolSlotKind InKind, int32 InIndex, float InCellSize, float InIconSize);
	void RefreshSlot(EAstrosolItemId Id, int32 Count, bool bSelected = false);
	void SetHighlighted(bool bSelected);
	EAstrosolSlotKind GetSlotKind() const { return SlotKind; }
	int32 GetSlotIndex() const { return SlotIndex; }
	EAstrosolItemId GetItemId() const { return ItemId; }
	void SetDragIconHidden(bool bHidden);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual void NativeOnDragCancelled(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	UPROPERTY()
	TObjectPtr<UAstrosolInventoryWidget> OwnerInventory;

	UPROPERTY()
	TObjectPtr<UBorder> SlotBorder;

	UPROPERTY()
	TObjectPtr<UImage> Icon;

	UPROPERTY()
	TObjectPtr<UTextBlock> CountText;

	EAstrosolSlotKind SlotKind = EAstrosolSlotKind::Backpack;
	int32 SlotIndex = INDEX_NONE;
	EAstrosolItemId ItemId = EAstrosolItemId::None;
	float CellSize = 88.0f;
	float IconSize = 72.0f;
	bool bBuilt = false;
	bool bDragIconHidden = false;
	bool bClickPending = false;

	void BuildSlot();
};
