#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolItemSlotWidget.generated.h"

class UAstrosolInventoryWidget;
class UBorder;
class UImage;
class UTextBlock;

UENUM()
enum class EAstrosolSlotKind : uint8
{
	Backpack,
	Equipment,
	Hotbar,
	Container
};

/**
 * One inventory, container, or equipment cell. It reports hover to its owner,
 * and the owner handles clicks so one place decides what happens to stacks.
 */
UCLASS()
class ASTROSOL_API UAstrosolItemSlotWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Ghost names the faint outline shown while the slot is empty. */
	void SetupSlot(UAstrosolInventoryWidget* InOwner, EAstrosolSlotKind InKind, int32 InIndex, const FLinearColor& InAccent, const FString& Ghost = FString());
	void RefreshSlot(EAstrosolItemId Id, int32 Count);
	void SetHighlighted(bool bSelected);
	EAstrosolSlotKind GetSlotKind() const { return SlotKind; }
	int32 GetSlotIndex() const { return SlotIndex; }
	EAstrosolItemId GetItemId() const { return ItemId; }
	float GetIconSize() const { return IconSize; }

protected:
	virtual void NativeConstruct() override;
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	UPROPERTY()
	TObjectPtr<UAstrosolInventoryWidget> OwnerInventory;
	UPROPERTY()
	TObjectPtr<UBorder> SlotBorder;
	UPROPERTY()
	TObjectPtr<UBorder> Glow;
	UPROPERTY()
	TObjectPtr<UImage> Icon;
	UPROPERTY()
	TObjectPtr<UImage> GhostIcon;
	UPROPERTY()
	TObjectPtr<UTextBlock> CountText;

	EAstrosolSlotKind SlotKind = EAstrosolSlotKind::Backpack;
	int32 SlotIndex = INDEX_NONE;
	EAstrosolItemId ItemId = EAstrosolItemId::None;
	int32 ShownCount = -1;
	float IconSize = 58.0f;
	FLinearColor Accent = FLinearColor::White;
	bool bHighlighted = false;
};
