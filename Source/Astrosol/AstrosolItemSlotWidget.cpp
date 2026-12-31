#include "AstrosolItemSlotWidget.h"

#include "AstrosolInventoryWidget.h"
#include "AstrosolUi.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"

void UAstrosolItemSlotWidget::SetupSlot(UAstrosolInventoryWidget* InOwner, EAstrosolSlotKind InKind, int32 InIndex, const FLinearColor& InAccent, const FString& Ghost)
{
	using namespace AstrosolUi;
	OwnerInventory = InOwner;
	SlotKind = InKind;
	SlotIndex = InIndex;
	Accent = InAccent;
	const FAstrosolUiTheme& T = Theme();
	const FAstrosolUiKit Kit(WidgetTree, Accent);
	IconSize = T.IconSize();

	UOverlay* Stack = Kit.Make<UOverlay>();
	Glow = Kit.Panel(nullptr, Box(Alpha(Accent, 0.16f)), FMargin(0.0f));
	Glow->SetVisibility(ESlateVisibility::HitTestInvisible);
	Glow->SetRenderOpacity(0.0f);
	Layer(Stack, Glow);
	if (!Ghost.IsEmpty())
	{
		GhostIcon = Kit.Glyph(Ghost, IconSize * 0.7f, Alpha(T.Muted, 0.4f));
		Layer(Stack, GhostIcon, HAlign_Center, VAlign_Center);
	}
	Icon = Kit.Make<UImage>();
	Layer(Stack, Kit.Sized(Icon, IconSize, IconSize), HAlign_Center, VAlign_Center);
	CountText = Kit.Number(TEXT(""));
	CountText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	CountText->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.9f));
	Layer(Stack, CountText, HAlign_Right, VAlign_Bottom, FMargin(0, 0, 5, 2));

	SlotBorder = Kit.Panel(Stack, SlotBrush(false, Accent), FMargin(0.0f));
	WidgetTree->RootWidget = Kit.Sized(SlotBorder, T.SlotSize, T.SlotSize);
	RefreshSlot(EAstrosolItemId::None, 0);
}

void UAstrosolItemSlotWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::Visible);
}

void UAstrosolItemSlotWidget::SetHighlighted(bool bSelected)
{
	if (SlotBorder && bHighlighted != bSelected)
	{
		bHighlighted = bSelected;
		SlotBorder->SetBrush(AstrosolUi::SlotBrush(bSelected, Accent));
	}
}

void UAstrosolItemSlotWidget::RefreshSlot(EAstrosolItemId Id, int32 Count)
{
	const EAstrosolItemId NewId = Count > 0 ? Id : EAstrosolItemId::None;
	const int32 NewCount = NewId == EAstrosolItemId::None ? 0 : Count;
	if (!Icon || (NewId == ItemId && NewCount == ShownCount))
	{
		return;
	}
	if (NewId != ItemId || ShownCount < 0)
	{
		AstrosolUi::SetItemIcon(Icon, NewId, IconSize);
		AstrosolUi::Show(GhostIcon, NewId == EAstrosolItemId::None, ESlateVisibility::HitTestInvisible);
	}
	ItemId = NewId;
	ShownCount = NewCount;
	const bool bCount = NewCount > 0 && SlotKind != EAstrosolSlotKind::Equipment;
	CountText->SetText(bCount ? FText::FromString(FString::FromInt(NewCount)) : FText::GetEmpty());
}

void UAstrosolItemSlotWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	AstrosolUi::Fade(Glow, 1.0f, AstrosolUi::Theme().HoverSeconds);
	if (OwnerInventory)
	{
		OwnerInventory->HandleSlotHover(SlotKind, SlotIndex);
	}
}

void UAstrosolItemSlotWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	AstrosolUi::Fade(Glow, 0.0f, AstrosolUi::Theme().HoverSeconds);
	if (OwnerInventory)
	{
		OwnerInventory->HandleSlotUnhover(SlotKind, SlotIndex);
	}
}
