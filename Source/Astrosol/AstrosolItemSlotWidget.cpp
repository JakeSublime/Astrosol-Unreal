#include "AstrosolItemSlotWidget.h"

#include "Astrosol.h"
#include "AstrosolItemDragOp.h"
#include "AstrosolInventoryWidget.h"
#include "AstrosolUiIcons.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Input/Events.h"
#include "Input/DragAndDrop.h"

void UAstrosolItemSlotWidget::SetupSlot(
	UAstrosolInventoryWidget* InOwner,
	EAstrosolSlotKind InKind,
	int32 InIndex,
	float InCellSize,
	float InIconSize)
{
	OwnerInventory = InOwner;
	SlotKind = InKind;
	SlotIndex = InIndex;
	CellSize = InCellSize;
	IconSize = InIconSize;
	BuildSlot();
	if (USizeBox* Size = Cast<USizeBox>(GetRootWidget()))
	{
		Size->SetWidthOverride(CellSize);
		Size->SetHeightOverride(CellSize);
		Size->SetMinDesiredWidth(CellSize);
		Size->SetMinDesiredHeight(CellSize);
		Size->SetMaxDesiredWidth(CellSize);
		Size->SetMaxDesiredHeight(CellSize);
	}
}

void UAstrosolItemSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
	BuildSlot();
}

void UAstrosolItemSlotWidget::BuildSlot()
{
	if (bBuilt || !WidgetTree)
	{
		return;
	}

	USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SlotSize"));
	SlotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SlotBorder"));
	UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("SlotOverlay"));
	USizeBox* IconBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("SlotIconSize"));
	Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SlotIcon"));
	CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SlotCount"));
	if (!Size || !SlotBorder || !Overlay || !IconBox || !Icon || !CountText)
	{
		AstrosolLogFailure(
			TEXT("AstrosolItemSlot build"),
			TEXT("UAstrosolItemSlotWidget::BuildSlot"),
			TEXT("Failed to create an inventory slot widget"));
		return;
	}

	Size->SetWidthOverride(CellSize);
	Size->SetHeightOverride(CellSize);
	Size->SetMinDesiredWidth(CellSize);
	Size->SetMinDesiredHeight(CellSize);
	Size->SetMaxDesiredWidth(CellSize);
	Size->SetMaxDesiredHeight(CellSize);
	SlotBorder->SetBrushColor(FLinearColor(0.28f, 0.30f, 0.32f, 1.0f));
	SlotBorder->SetPadding(FMargin(1.0f));
	UBorder* Inner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SlotInner"));
	if (!Inner)
	{
		AstrosolLogFailure(
			TEXT("AstrosolItemSlot inner"),
			TEXT("UAstrosolItemSlotWidget::BuildSlot"),
			TEXT("Failed to create the inner slot border"));
		return;
	}
	Inner->SetBrushColor(FLinearColor(0.05f, 0.055f, 0.06f, 1.0f));
	Inner->SetPadding(FMargin(4.0f));
	IconBox->SetWidthOverride(IconSize);
	IconBox->SetHeightOverride(IconSize);
	IconBox->SetContent(Icon);
	CountText->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.88f, 0.86f, 1.0f)));
	FSlateFontInfo Font = CountText->GetFont();
	Font.Size = 10;
	CountText->SetFont(Font);
	if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(IconBox))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(CountText))
	{
		CountSlot->SetHorizontalAlignment(HAlign_Right);
		CountSlot->SetVerticalAlignment(VAlign_Top);
		CountSlot->SetPadding(FMargin(0.0f, 2.0f, 3.0f, 0.0f));
	}
	Inner->SetContent(Overlay);
	SlotBorder->SetContent(Inner);
	Size->SetContent(SlotBorder);
	WidgetTree->RootWidget = Size;
	bBuilt = true;
}

void UAstrosolItemSlotWidget::SetHighlighted(bool bSelected)
{
	if (SlotBorder)
	{
		SlotBorder->SetBrushColor(bSelected
			? FLinearColor(0.86f, 0.68f, 0.22f, 1.0f)
			: FLinearColor(0.28f, 0.30f, 0.32f, 1.0f));
		SlotBorder->SetPadding(FMargin(bSelected ? 2.0f : 1.0f));
	}
}

void UAstrosolItemSlotWidget::RefreshSlot(EAstrosolItemId Id, int32 Count, bool bSelected)
{
	BuildSlot();
	ItemId = (Id == EAstrosolItemId::None || Count <= 0) ? EAstrosolItemId::None : Id;
	SetHighlighted(bSelected);
	if (Icon)
	{
		if (ItemId == EAstrosolItemId::None)
		{
			Icon->SetVisibility(ESlateVisibility::Hidden);
		}
		else if (UTexture2D* Texture = AstrosolLoadItemIcon(ItemId))
		{
			Icon->SetBrushFromTexture(Texture, false);
			FSlateBrush Brush = Icon->GetBrush();
			Brush.ImageSize = FVector2D(IconSize, IconSize);
			Icon->SetBrush(Brush);
			Icon->SetVisibility(bDragIconHidden ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolItemSlot icon"),
				TEXT("UAstrosolItemSlotWidget::RefreshSlot"),
				FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(ItemId)));
			Icon->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	if (CountText)
	{
		CountText->SetText(ItemId == EAstrosolItemId::None || Count <= 0
			? FText::GetEmpty()
			: FText::FromString(FString::FromInt(Count)));
	}
}

FReply UAstrosolItemSlotWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		if (OwnerInventory)
		{
			OwnerInventory->HandleSlotRightClick(SlotKind, SlotIndex, InMouseEvent.GetScreenSpacePosition());
		}
		return FReply::Handled();
	}

	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bClickPending = true;
		if (ItemId != EAstrosolItemId::None)
		{
			if (SlotKind == EAstrosolSlotKind::Equipment && SlotIndex == 0)
			{
				return FReply::Handled();
			}
			return FReply::Handled().DetectDrag(TakeWidget(), EKeys::LeftMouseButton);
		}
		return FReply::Handled();
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UAstrosolItemSlotWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && bClickPending)
	{
		bClickPending = false;
		if (OwnerInventory)
		{
			OwnerInventory->HandleSlotLeftClick(SlotKind, SlotIndex);
		}
		return FReply::Handled();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void UAstrosolItemSlotWidget::NativeOnDragDetected(
	const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent,
	UDragDropOperation*& OutOperation)
{
	if (ItemId == EAstrosolItemId::None)
	{
		return;
	}
	if (SlotKind == EAstrosolSlotKind::Equipment && SlotIndex == 0)
	{
		return;
	}

	UAstrosolItemDragOp* Operation = NewObject<UAstrosolItemDragOp>(this);
	if (!Operation)
	{
		AstrosolLogFailure(
			TEXT("AstrosolItemSlot drag"),
			TEXT("UAstrosolItemSlotWidget::NativeOnDragDetected"),
			TEXT("Failed to create a drag operation"));
		return;
	}
	Operation->SourceKind = SlotKind;
	Operation->SourceIndex = SlotIndex;
	Operation->ItemId = ItemId;
	Operation->SourceSlot = this;
	Operation->Pivot = EDragPivot::CenterCenter;

	UImage* DragIcon = NewObject<UImage>(Operation);
	if (!DragIcon)
	{
		AstrosolLogFailure(
			TEXT("AstrosolItemSlot drag visual"),
			TEXT("UAstrosolItemSlotWidget::NativeOnDragDetected"),
			TEXT("Failed to create the item icon drag visual"));
		return;
	}
	if (Icon)
	{
		DragIcon->SetBrush(Icon->GetBrush());
	}
	DragIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	Operation->DefaultDragVisual = DragIcon;
	SetDragIconHidden(true);
	OutOperation = Operation;
	bClickPending = false;
	if (OwnerInventory)
	{
		OwnerInventory->HideActionMenu();
	}
}

void UAstrosolItemSlotWidget::SetDragIconHidden(bool bHidden)
{
	bDragIconHidden = bHidden;
	if (!Icon)
	{
		return;
	}
	if (ItemId == EAstrosolItemId::None)
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
		return;
	}
	Icon->SetVisibility(bDragIconHidden ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
}

void UAstrosolItemSlotWidget::NativeOnDragCancelled(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation)
{
	SetDragIconHidden(false);
	Super::NativeOnDragCancelled(InDragDropEvent, InOperation);
}

bool UAstrosolItemSlotWidget::NativeOnDragOver(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	return Cast<UAstrosolItemDragOp>(InOperation) != nullptr;
}

bool UAstrosolItemSlotWidget::NativeOnDrop(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	UAstrosolItemDragOp* Drag = Cast<UAstrosolItemDragOp>(InOperation);
	if (!Drag || !OwnerInventory)
	{
		return false;
	}
	return OwnerInventory->HandleSlotDrop(Drag->SourceKind, Drag->SourceIndex, SlotKind, SlotIndex);
}

void UAstrosolItemSlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	if (OwnerInventory && SlotKind == EAstrosolSlotKind::Backpack)
	{
		OwnerInventory->SetHoveredBackpackIndex(SlotIndex);
	}
}

void UAstrosolItemSlotWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	if (OwnerInventory && SlotKind == EAstrosolSlotKind::Backpack)
	{
		OwnerInventory->ClearHoveredBackpackIndex(SlotIndex);
	}
}
