#include "AstrosolItemSlotWidget.h"

#include "Astrosol.h"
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
			Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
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

void UAstrosolItemSlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	if (OwnerInventory)
	{
		OwnerInventory->HandleSlotHover(SlotKind, SlotIndex);
	}
}

void UAstrosolItemSlotWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	if (OwnerInventory)
	{
		OwnerInventory->HandleSlotUnhover(SlotKind, SlotIndex);
	}
}
