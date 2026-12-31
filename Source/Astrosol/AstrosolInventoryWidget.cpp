#include "AstrosolInventoryWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolHudWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemSlotWidget.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolUiIcons.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Framework/Application/SlateApplication.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Widget.h"
#include "Engine/Texture2D.h"
#include "Input/Events.h"
#include "Styling/SlateTypes.h"

void UAstrosolCraftAction::HandleClick()
{
	if (OwnerWidget)
	{
		OwnerWidget->HandleCraftAction(RecipeSlot, Action);
	}
}

void UAstrosolRecipeSelect::HandleClick()
{
	if (OwnerWidget)
	{
		OwnerWidget->HandleRecipeClick(RecipeSlot);
	}
}

namespace AstrosolInvUi
{
	const FLinearColor Panel(0.03f, 0.035f, 0.04f, 0.94f);
	const FLinearColor Slot(0.05f, 0.055f, 0.06f, 1.0f);
	const FLinearColor SlotEdge(0.28f, 0.30f, 0.32f, 1.0f);
	const FLinearColor Text(0.86f, 0.88f, 0.86f, 1.0f);
	const FLinearColor Muted(0.58f, 0.60f, 0.58f, 1.0f);
	const FLinearColor Gold(0.86f, 0.68f, 0.22f, 1.0f);
	const FLinearColor EmptyInfo(0.28f, 0.29f, 0.30f, 0.96f);
	constexpr float PanelPadX = 16.0f;
	constexpr float PanelPadY = 12.0f;
	constexpr float Cell = 88.0f;
	constexpr float CellPadX = 4.0f;
	constexpr float CellPadY = 6.0f;
	constexpr float BackpackIcon = 72.0f;
	constexpr float EquipIcon = 72.0f;
	constexpr float QueueCell = 72.0f;
	constexpr float QueueIcon = 56.0f;
	constexpr float QueuePadX = 3.0f;
	constexpr float RecipeIcon = 46.0f;
	constexpr float InfoWidth = 240.0f;
	constexpr float InfoHeight = 360.0f;
	constexpr float InfoGap = 16.0f;
	constexpr float BackpackGridWidth =
		AstrosolItems::BackpackColumns * (Cell + CellPadX * 2.0f);
	constexpr float QueueRowWidth =
		AstrosolItems::CraftQueueSlots * (QueueCell + QueuePadX * 2.0f);
	constexpr float CardWidth =
		(BackpackGridWidth > QueueRowWidth ? BackpackGridWidth : QueueRowWidth) + PanelPadX * 2.0f;
	constexpr float TitleHeight = 27.0f;
	constexpr float ButtonHeight = 32.0f;
	constexpr float HintHeight = 48.0f;
	constexpr float IntegrityHeight = 19.0f;
	constexpr float EquipLabelHeight = 16.0f;
	constexpr int32 BackpackRows = AstrosolItems::BackpackSlots / AstrosolItems::BackpackColumns;
	constexpr float InventoryContentHeight =
		TitleHeight + 6.0f
		+ ButtonHeight
		+ 6.0f + HintHeight + 4.0f
		+ IntegrityHeight
		+ 4.0f + 6.0f + CellPadY + Cell + EquipLabelHeight + CellPadY
		+ BackpackRows * (Cell + CellPadY * 2.0f);
	constexpr float CardHeight = InventoryContentHeight + PanelPadY * 2.0f;
}

void UAstrosolInventoryWidget::SetOwnerCharacter(AAstrosolCharacter* InCharacter)
{
	OwnerCharacter = InCharacter;
	RefreshInventory();
}

void UAstrosolInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(true);
	BuildInventory();
	ShowInventory();
	RefreshInventory();
}

UButton* UAstrosolInventoryWidget::MakeTextButton(const FName& Name, const FString& Label)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Button || !Text)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory button"),
			TEXT("UAstrosolInventoryWidget::MakeTextButton"),
			TEXT("Failed to create an inventory button"));
		return nullptr;
	}
	Text->SetText(FText::FromString(Label));
	Text->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
	FSlateFontInfo Font = Text->GetFont();
	Font.Size = 12;
	Text->SetFont(Font);
	Button->SetContent(Text);
	return Button;
}

UBorder* UAstrosolInventoryWidget::MakeInfoWindow(
	const FName& PanelName,
	TObjectPtr<UTextBlock>& OutName,
	TObjectPtr<UTextBlock>& OutBlurb)
{
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), PanelName);
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	OutName = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	OutBlurb = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Panel || !Box || !OutName || !OutBlurb)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory item info"),
			TEXT("UAstrosolInventoryWidget::MakeInfoWindow"),
			TEXT("Failed to create a persistent info window"));
		return nullptr;
	}

	Panel->SetBrushColor(AstrosolInvUi::EmptyInfo);
	Panel->SetPadding(FMargin(12.0f, 10.0f));
	Panel->SetVisibility(ESlateVisibility::Visible);
	OutName->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Gold));
	OutBlurb->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
	OutBlurb->SetAutoWrapText(true);
	FSlateFontInfo NameFont = OutName->GetFont();
	NameFont.Size = 16;
	OutName->SetFont(NameFont);
	FSlateFontInfo BlurbFont = OutBlurb->GetFont();
	BlurbFont.Size = 13;
	OutBlurb->SetFont(BlurbFont);
	Box->AddChildToVerticalBox(OutName);
	if (UVerticalBoxSlot* BlurbSlot = Box->AddChildToVerticalBox(OutBlurb))
	{
		BlurbSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 0.0f));
	}
	Panel->SetContent(Box);
	return Panel;
}

void UAstrosolInventoryWidget::SetInfoWindowShown(UBorder* Panel, bool bShown)
{
	if (!Panel)
	{
		return;
	}

	const ESlateVisibility Shown = bShown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	Panel->SetVisibility(Shown);
	if (UWidget* InfoParent = Panel->GetParent())
	{
		InfoParent->SetVisibility(Shown);
	}
}

USizeBox* UAstrosolInventoryWidget::AddCanvasInfoWindow(UCanvasPanel* Root, UBorder* Panel, const FName& SizeName)
{
	if (!Root || !Panel || !WidgetTree)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory info window"),
			TEXT("UAstrosolInventoryWidget::AddCanvasInfoWindow"),
			TEXT("Canvas, panel, or widget tree was missing for an info window"));
		return nullptr;
	}

	USizeBox* InfoSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), SizeName);
	if (!InfoSize)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory info window"),
			TEXT("UAstrosolInventoryWidget::AddCanvasInfoWindow"),
			TEXT("Failed to size an info window"));
		return nullptr;
	}

	InfoSize->SetWidthOverride(AstrosolInvUi::InfoWidth);
	InfoSize->SetHeightOverride(AstrosolInvUi::InfoHeight);
	InfoSize->SetMinDesiredWidth(AstrosolInvUi::InfoWidth);
	InfoSize->SetMinDesiredHeight(AstrosolInvUi::InfoHeight);
	InfoSize->SetContent(Panel);
	if (UCanvasPanelSlot* InfoSlot = Root->AddChildToCanvas(InfoSize))
	{
		InfoSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		InfoSlot->SetAlignment(FVector2D(0.0f, 0.5f));
		InfoSlot->SetPosition(FVector2D(AstrosolInvUi::CardWidth * 0.5f + AstrosolInvUi::InfoGap, 0.0f));
		InfoSlot->SetAutoSize(false);
		InfoSlot->SetSize(FVector2D(AstrosolInvUi::InfoWidth, AstrosolInvUi::InfoHeight));
		InfoSlot->SetZOrder(30);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory info window"),
			TEXT("UAstrosolInventoryWidget::AddCanvasInfoWindow"),
			TEXT("Failed to place an info window on the inventory canvas"));
	}
	return InfoSize;
}

void UAstrosolInventoryWidget::ApplyIcon(UImage* Icon, EAstrosolItemId Id, float IconSize)
{
	if (!Icon)
	{
		return;
	}
	if (Id == EAstrosolItemId::None)
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
		return;
	}
	if (UTexture2D* Texture = AstrosolLoadItemIcon(Id))
	{
		Icon->SetBrushFromTexture(Texture, false);
		FSlateBrush Brush = Icon->GetBrush();
		Brush.ImageSize = FVector2D(IconSize, IconSize);
		Icon->SetBrush(Brush);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		Icon->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UAstrosolInventoryWidget::FillRecipeIcon(UCanvasPanel* Box, EAstrosolRecipeId RecipeId, float IconSize)
{
	if (!Box || !WidgetTree)
	{
		return;
	}
	Box->ClearChildren();
	const FAstrosolCraftRecipe* Recipe = RecipeId != EAstrosolRecipeId::None ? AstrosolCraft::FindRecipe(RecipeId) : nullptr;
	if (!Recipe)
	{
		return;
	}
	const int32 Count = Recipe->Outputs.Num();
	const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count)));
	const int32 Rows = Count > 0 ? FMath::DivideAndRoundUp(Count, Columns) : 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		float Size = IconSize;
		FVector2D At = FVector2D::ZeroVector;
		if (Count == 2)
		{
			// Side by side, with the first output in front and a little lower.
			Size = IconSize * 0.74f;
			const float Travel = IconSize - Size;
			At = Index == 0 ? FVector2D(0.0f, Travel) : FVector2D(Travel, 0.0f);
		}
		else if (Count > 2)
		{
			Size = IconSize / Columns;
			const int32 Row = Index / Columns;
			const int32 InRow = FMath::Min(Columns, Count - Row * Columns);
			At = FVector2D((IconSize - InRow * Size) * 0.5f + (Index % Columns) * Size, (IconSize - Rows * Size) * 0.5f + Row * Size);
		}
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		if (!Icon)
		{
			AstrosolLogFailure(TEXT("AstrosolInventory recipe icon"), TEXT("UAstrosolInventoryWidget::FillRecipeIcon"), TEXT("Failed to create a recipe icon image"));
			continue;
		}
		ApplyIcon(Icon, Recipe->Outputs[Index].Id, Size);
		if (UCanvasPanelSlot* IconSlot = Box->AddChildToCanvas(Icon))
		{
			IconSlot->SetPosition(At);
			IconSlot->SetSize(FVector2D(Size, Size));
			IconSlot->SetZOrder(Count - Index);
		}
	}
}

void UAstrosolInventoryWidget::BuildInventory()
{
	if (bBuilt || !WidgetTree)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("InventoryRoot"));
	if (!Root)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory root"),
			TEXT("UAstrosolInventoryWidget::BuildInventory"),
			TEXT("Failed to create the inventory canvas"));
		return;
	}
	WidgetTree->RootWidget = Root;
	RootCanvas = Root;
	Settings = FAstrosolInventorySettings::Load();

	USizeBox* CardSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("InventoryCardSize"));
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("InventoryPanel"));
	if (!CardSize || !Panel)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory card"),
			TEXT("UAstrosolInventoryWidget::BuildInventory"),
			TEXT("Failed to create the inventory card"));
		return;
	}
	CardSize->SetWidthOverride(AstrosolInvUi::CardWidth);
	CardSize->SetHeightOverride(AstrosolInvUi::CardHeight);
	Panel->SetBrushColor(AstrosolInvUi::Panel);
	Panel->SetPadding(FMargin(16.0f, 12.0f));
	CardSize->SetContent(Panel);
	CardRoot = CardSize;
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(CardSize))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	if (UButton* CloseButton = MakeTextButton(TEXT("CloseInventory"), TEXT("X")))
	{
		CloseButton->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleCloseInventory);
		USizeBox* CloseSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CloseInventorySize"));
		if (CloseSize)
		{
			CloseSize->SetWidthOverride(28.0f);
			CloseSize->SetHeightOverride(28.0f);
			CloseSize->SetContent(CloseButton);
			CardClose = CloseSize;
			if (UCanvasPanelSlot* CloseSlot = Root->AddChildToCanvas(CloseSize))
			{
				CloseSlot->SetAnchors(FAnchors(0.5f, 0.5f));
				CloseSlot->SetAlignment(FVector2D(1.0f, 0.0f));
				CloseSlot->SetPosition(FVector2D(AstrosolInvUi::CardWidth * 0.5f - 8.0f, -AstrosolInvUi::CardHeight * 0.5f + 8.0f));
				CloseSlot->SetAutoSize(false);
				CloseSlot->SetSize(FVector2D(28.0f, 28.0f));
				CloseSlot->SetZOrder(50);
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolInventory close button"),
					TEXT("UAstrosolInventoryWidget::BuildInventory"),
					TEXT("Failed to place the inventory close button on the canvas"));
			}
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory close button"),
				TEXT("UAstrosolInventoryWidget::BuildInventory"),
				TEXT("Failed to create the inventory close button size box"));
		}
	}

	UVerticalBox* Pages = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Pages"));
	Panel->SetContent(Pages);

	InventoryPage = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryPage"));
	CraftingPage = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CraftingPage"));
	Pages->AddChildToVerticalBox(InventoryPage);
	if (UVerticalBoxSlot* CraftingPageSlot = Pages->AddChildToVerticalBox(CraftingPage))
	{
		CraftingPageSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	if (UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InventoryTitle")))
	{
		Title->SetText(FText::FromString(TEXT("INVENTORY")));
		Title->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
		Title->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = Title->GetFont();
		Font.Size = 20;
		Title->SetFont(Font);
		if (UVerticalBoxSlot* TitleSlot = InventoryPage->AddChildToVerticalBox(Title))
		{
			TitleSlot->SetHorizontalAlignment(HAlign_Fill);
			TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		}
	}

	if (UButton* CraftingButton = MakeTextButton(TEXT("OpenCrafting"), TEXT("Crafting  →")))
	{
		CraftingButton->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::ShowCrafting);
		InventoryPage->AddChildToVerticalBox(CraftingButton);
	}

	if (UTextBlock* Hint = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InventoryHint")))
	{
		Hint->SetText(FText::FromString(HintText(false)));
		Hint->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Muted));
		Hint->SetJustification(ETextJustify::Center);
		Hint->SetAutoWrapText(true);
		FSlateFontInfo Font = Hint->GetFont();
		Font.Size = 11;
		Hint->SetFont(Font);
		if (UVerticalBoxSlot* HintSlot = InventoryPage->AddChildToVerticalBox(Hint))
		{
			HintSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 4.0f));
		}
	}

	IntegrityText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("IntegrityText"));
	if (IntegrityText)
	{
		IntegrityText->SetText(FText::FromString(TEXT("Suit integrity 50%")));
		IntegrityText->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Gold));
		IntegrityText->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = IntegrityText->GetFont();
		Font.Size = 14;
		IntegrityText->SetFont(Font);
		InventoryPage->AddChildToVerticalBox(IntegrityText);
	}

	UHorizontalBox* EquipRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EquipRow"));
	if (UVerticalBoxSlot* EquipRowSlot = InventoryPage->AddChildToVerticalBox(EquipRow))
	{
		EquipRowSlot->SetHorizontalAlignment(HAlign_Center);
		EquipRowSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 6.0f));
	}
	const TCHAR* EquipLabels[] = { TEXT("Suit"), TEXT("Converter"), TEXT("Upgrade"), TEXT("Upgrade"), TEXT("Upgrade") };
	for (int32 Index = 0; Index < 5; ++Index)
	{
		UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UAstrosolItemSlotWidget* SlotWidget = CreateWidget<UAstrosolItemSlotWidget>(this, UAstrosolItemSlotWidget::StaticClass());
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (!Column || !SlotWidget || !Label)
		{
			continue;
		}
		SlotWidget->SetupSlot(this, EAstrosolSlotKind::Equipment, Index, AstrosolInvUi::Cell, AstrosolInvUi::EquipIcon);
		Label->SetText(FText::FromString(EquipLabels[Index]));
		Label->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Muted));
		Label->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = 12;
		Label->SetFont(Font);
		Column->AddChildToVerticalBox(SlotWidget);
		if (UVerticalBoxSlot* LabelSlot = Column->AddChildToVerticalBox(Label))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
		}
		if (UHorizontalBoxSlot* EquipSlot = EquipRow->AddChildToHorizontalBox(Column))
		{
			EquipSlot->SetPadding(FMargin(4.0f, 6.0f));
		}
		EquipSlots.Add(SlotWidget);
	}

	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("BackpackGrid"));
	if (Grid)
	{
		Grid->SetSlotPadding(FMargin(4.0f, 6.0f));
	}
	if (UVerticalBoxSlot* GridBoxSlot = InventoryPage->AddChildToVerticalBox(Grid))
	{
		GridBoxSlot->SetHorizontalAlignment(HAlign_Center);
	}
	for (int32 Index = 0; Index < AstrosolItems::BackpackSlots; ++Index)
	{
		UAstrosolItemSlotWidget* SlotWidget = CreateWidget<UAstrosolItemSlotWidget>(this, UAstrosolItemSlotWidget::StaticClass());
		if (!SlotWidget)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory backpack slot"),
				TEXT("UAstrosolInventoryWidget::BuildInventory"),
				TEXT("Failed to create a backpack slot"));
			continue;
		}
		SlotWidget->SetupSlot(this, EAstrosolSlotKind::Backpack, Index, AstrosolInvUi::Cell, AstrosolInvUi::BackpackIcon);
		if (UUniformGridSlot* GridSlot = Grid->AddChildToUniformGrid(SlotWidget, Index / AstrosolItems::BackpackColumns, Index % AstrosolItems::BackpackColumns))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Center);
		}
		BackpackSlots.Add(SlotWidget);
	}

	ItemInfoPanel = MakeInfoWindow(TEXT("ItemInfoPanel"), ItemInfoName, ItemInfoBlurb);
	if (ItemInfoPanel)
	{
		if (!AddCanvasInfoWindow(Root, ItemInfoPanel, TEXT("ItemInfoSize")))
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory item info"),
				TEXT("UAstrosolInventoryWidget::BuildInventory"),
				TEXT("Failed to place the inventory item info panel"));
		}
	}

	CraftInfoPanel = MakeInfoWindow(TEXT("CraftInfoPanel"), CraftInfoName, CraftInfoBlurb);
	if (CraftInfoPanel)
	{
		if (!AddCanvasInfoWindow(Root, CraftInfoPanel, TEXT("CraftInfoSize")))
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory craft info"),
				TEXT("UAstrosolInventoryWidget::BuildInventory"),
				TEXT("Failed to place the crafting info panel"));
		}
	}

	BuildTransfer();

	ActionMenu = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("ActionMenu"));
	if (ActionMenu)
	{
		ActionMenu->SetBrushColor(FLinearColor(0.05f, 0.058f, 0.068f, 0.96f));
		ActionMenu->SetPadding(FMargin(4.0f));
		ActionMenu->SetVisibility(ESlateVisibility::Collapsed);
		if (UButton* UseButton = MakeTextButton(TEXT("ActionUse"), TEXT("Use")))
		{
			UseButton->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleUseAction);
			ActionMenu->SetContent(UseButton);
		}
		if (UCanvasPanelSlot* MenuSlot = Root->AddChildToCanvas(ActionMenu))
		{
			MenuSlot->SetAutoSize(true);
			MenuSlot->SetZOrder(40);
		}
	}

	if (UTextBlock* CraftTitle = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CraftingTitle")))
	{
		CraftTitle->SetText(FText::FromString(TEXT("CRAFTING")));
		CraftTitle->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
		CraftTitle->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = CraftTitle->GetFont();
		Font.Size = 20;
		CraftTitle->SetFont(Font);
		CraftingPage->AddChildToVerticalBox(CraftTitle);
	}

	if (UButton* BackButton = MakeTextButton(TEXT("BackToInventory"), TEXT("←  Inventory")))
	{
		BackButton->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::ShowInventory);
		CraftingPage->AddChildToVerticalBox(BackButton);
	}

	CraftStatusText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("CraftStatus"));
	if (CraftStatusText)
	{
		CraftStatusText->SetText(FText::FromString(TEXT("Idle")));
		CraftStatusText->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Muted));
		CraftStatusText->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = CraftStatusText->GetFont();
		Font.Size = 12;
		CraftStatusText->SetFont(Font);
		if (UVerticalBoxSlot* StatusSlot = CraftingPage->AddChildToVerticalBox(CraftStatusText))
		{
			StatusSlot->SetPadding(FMargin(0.0f, 6.0f));
		}
	}

	UHorizontalBox* QueueRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("QueueRow"));
	if (UVerticalBoxSlot* QueueRowSlot = CraftingPage->AddChildToVerticalBox(QueueRow))
	{
		QueueRowSlot->SetHorizontalAlignment(HAlign_Center);
	}
	for (int32 Index = 0; Index < AstrosolItems::CraftQueueSlots; ++Index)
	{
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UCanvasPanel* Icon = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		if (!Size || !Edge || !Frame || !IconSize || !Icon)
		{
			continue;
		}
		Size->SetWidthOverride(AstrosolInvUi::QueueCell);
		Size->SetHeightOverride(AstrosolInvUi::QueueCell);
		Size->SetMinDesiredWidth(AstrosolInvUi::QueueCell);
		Size->SetMinDesiredHeight(AstrosolInvUi::QueueCell);
		Size->SetMaxDesiredWidth(AstrosolInvUi::QueueCell);
		Size->SetMaxDesiredHeight(AstrosolInvUi::QueueCell);
		Edge->SetBrushColor(AstrosolInvUi::SlotEdge);
		Edge->SetPadding(FMargin(1.0f));
		Edge->SetClipping(EWidgetClipping::ClipToBounds);
		Frame->SetBrushColor(AstrosolInvUi::Slot);
		Frame->SetPadding(FMargin(4.0f));
		Frame->SetClipping(EWidgetClipping::ClipToBounds);
		IconSize->SetWidthOverride(AstrosolInvUi::QueueIcon);
		IconSize->SetHeightOverride(AstrosolInvUi::QueueIcon);
		IconSize->SetContent(Icon);
		Frame->SetContent(IconSize);
		Edge->SetContent(Frame);
		Size->SetContent(Edge);
		if (UHorizontalBoxSlot* QueueSlot = QueueRow->AddChildToHorizontalBox(Size))
		{
			QueueSlot->SetPadding(FMargin(3.0f, 4.0f));
		}
		QueueIcons.Add(Icon);
		QueueShown.Add(EAstrosolRecipeId::None);
	}

	UVerticalBox* RecipeColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RecipeColumn"));
	if (RecipeColumn)
	{
		if (UVerticalBoxSlot* RecipeColumnSlot = CraftingPage->AddChildToVerticalBox(RecipeColumn))
		{
			RecipeColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			RecipeColumnSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 0.0f));
		}
		RecipeHost = RecipeColumn;
		BuildRecipeGrid(RecipeColumn);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft body"),
			TEXT("UAstrosolInventoryWidget::BuildInventory"),
			TEXT("Failed to create the crafting recipe column"));
		RecipeHost = CraftingPage;
		BuildRecipeGrid(CraftingPage);
	}

	ClearInfoSelection();
	bBuilt = true;
}

UButton* UAstrosolInventoryWidget::BindCraftButton(const FName& Name, const FString& Label, int32 RecipeSlot, int32 Action)
{
	UButton* Button = MakeTextButton(Name, Label);
	if (!Button)
	{
		return nullptr;
	}

	UAstrosolCraftAction* Click = NewObject<UAstrosolCraftAction>(this);
	if (!Click)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft click"),
			TEXT("UAstrosolInventoryWidget::BindCraftButton"),
			TEXT("Failed to create a craft button handler"));
		return Button;
	}
	Click->OwnerWidget = this;
	Click->RecipeSlot = RecipeSlot;
	Click->Action = Action;
	CraftActions.Add(Click);
	Button->OnClicked.AddDynamic(Click, &UAstrosolCraftAction::HandleClick);
	return Button;
}

void UAstrosolInventoryWidget::BuildRecipeGrid(UVerticalBox* Page)
{
	if (!Page || !WidgetTree)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory recipe grid"),
			TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
			TEXT("Crafting page was missing when the recipe grid was built"));
		return;
	}

	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	const EAstrosolCraftTier CrafterTier = Inventory ? Inventory->GetCrafterTier() : EAstrosolCraftTier::Survival;
	BuiltCrafterTier = CrafterTier;
	AstrosolCraft::RecipesForCrafter(CrafterTier, VisibleRecipes);
	CraftCounts.Init(0, VisibleRecipes.Num());
	LastCraftMax.Init(-1, VisibleRecipes.Num());
	CraftCountTouched.Init(0, VisibleRecipes.Num());
	RecipeCountTexts.Reset();
	CraftActions.Reset();
	RecipeSelects.Reset();
	RecipeIconBorders.Reset();

	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("RecipeScroll"));
	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("RecipeGrid"));
	if (!Scroll || !Grid)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory recipe grid"),
			TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
			TEXT("Failed to create the crafting recipe grid"));
		return;
	}

	for (int32 RecipeIndex = 0; RecipeIndex < VisibleRecipes.Num(); ++RecipeIndex)
	{
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(VisibleRecipes[RecipeIndex]);
		if (!Recipe)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory recipe row"),
				TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
				TEXT("A visible recipe id was missing from the recipe list"));
			continue;
		}

		UVerticalBox* Card = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		UHorizontalBox* Header = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UBorder* IconBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		UButton* IconButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		USizeBox* IconImageSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UCanvasPanel* Icon = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
		UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		UHorizontalBox* Controls = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (!Card || !Header || !IconSize || !IconBorder || !IconButton || !IconImageSize || !Icon || !Title || !Controls || !CountText)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory recipe card"),
				TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
				TEXT("Failed to create a crafting recipe card"));
			continue;
		}

		IconSize->SetWidthOverride(AstrosolInvUi::RecipeIcon + 8.0f);
		IconSize->SetHeightOverride(AstrosolInvUi::RecipeIcon + 8.0f);
		IconSize->SetMinDesiredWidth(AstrosolInvUi::RecipeIcon + 8.0f);
		IconSize->SetMinDesiredHeight(AstrosolInvUi::RecipeIcon + 8.0f);
		IconSize->SetMaxDesiredWidth(AstrosolInvUi::RecipeIcon + 8.0f);
		IconSize->SetMaxDesiredHeight(AstrosolInvUi::RecipeIcon + 8.0f);
		IconBorder->SetBrushColor(AstrosolInvUi::SlotEdge);
		IconBorder->SetPadding(FMargin(2.0f));
		IconImageSize->SetWidthOverride(AstrosolInvUi::RecipeIcon);
		IconImageSize->SetHeightOverride(AstrosolInvUi::RecipeIcon);
		IconImageSize->SetMinDesiredWidth(AstrosolInvUi::RecipeIcon);
		IconImageSize->SetMinDesiredHeight(AstrosolInvUi::RecipeIcon);
		IconImageSize->SetMaxDesiredWidth(AstrosolInvUi::RecipeIcon);
		IconImageSize->SetMaxDesiredHeight(AstrosolInvUi::RecipeIcon);
		Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
		FillRecipeIcon(Icon, Recipe->Id, AstrosolInvUi::RecipeIcon);
		IconImageSize->SetContent(Icon);
		FButtonStyle IconStyle = IconButton->GetStyle();
		IconStyle.Normal.TintColor = FSlateColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		IconStyle.Hovered.TintColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.08f));
		IconStyle.Pressed.TintColor = FSlateColor(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f));
		IconStyle.NormalPadding = FMargin(0.0f);
		IconStyle.PressedPadding = FMargin(0.0f);
		IconButton->SetStyle(IconStyle);
		IconButton->SetContent(IconImageSize);
		IconBorder->SetContent(IconButton);
		IconSize->SetContent(IconBorder);
		if (UHorizontalBoxSlot* IconSlot = Header->AddChildToHorizontalBox(IconSize))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetHorizontalAlignment(HAlign_Left);
		}
		RecipeIconBorders.Add(IconBorder);

		UAstrosolRecipeSelect* Select = NewObject<UAstrosolRecipeSelect>(this);
		if (Select)
		{
			Select->OwnerWidget = this;
			Select->RecipeSlot = RecipeIndex;
			RecipeSelects.Add(Select);
			IconButton->OnClicked.AddDynamic(Select, &UAstrosolRecipeSelect::HandleClick);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory recipe click"),
				TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
				TEXT("Failed to create a recipe icon click handler"));
		}

		Title->SetText(FText::FromString(Recipe->Title));
		Title->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
		FSlateFontInfo TitleFont = Title->GetFont();
		TitleFont.Size = 12;
		Title->SetFont(TitleFont);
		if (UHorizontalBoxSlot* TitleSlot = Header->AddChildToHorizontalBox(Title))
		{
			TitleSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
			TitleSlot->SetVerticalAlignment(VAlign_Center);
		}

		Card->AddChildToVerticalBox(Header);
		Card->SetToolTipText(FText::FromString(AstrosolCraft::IngredientLine(*Recipe)));

		if (UButton* MinButton = BindCraftButton(*FString::Printf(TEXT("CraftMin%d"), RecipeIndex), TEXT("Min"), RecipeIndex, 0))
		{
			Controls->AddChildToHorizontalBox(MinButton);
		}
		if (UButton* DownButton = BindCraftButton(*FString::Printf(TEXT("CraftDown%d"), RecipeIndex), TEXT("-"), RecipeIndex, 1))
		{
			Controls->AddChildToHorizontalBox(DownButton);
		}
		CountText->SetText(FText::FromString(TEXT("0")));
		CountText->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
		Controls->AddChildToHorizontalBox(CountText);
		if (UButton* UpButton = BindCraftButton(*FString::Printf(TEXT("CraftUp%d"), RecipeIndex), TEXT("+"), RecipeIndex, 2))
		{
			Controls->AddChildToHorizontalBox(UpButton);
		}
		if (UButton* MaxButton = BindCraftButton(*FString::Printf(TEXT("CraftMax%d"), RecipeIndex), TEXT("Max"), RecipeIndex, 3))
		{
			Controls->AddChildToHorizontalBox(MaxButton);
		}
		if (UButton* CraftButton = BindCraftButton(*FString::Printf(TEXT("CraftNow%d"), RecipeIndex), TEXT("Craft"), RecipeIndex, 4))
		{
			Controls->AddChildToHorizontalBox(CraftButton);
		}
		Card->AddChildToVerticalBox(Controls);
		RecipeCountTexts.Add(CountText);

		if (UUniformGridSlot* GridSlot = Grid->AddChildToUniformGrid(Card, RecipeIndex / 2, RecipeIndex % 2))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Fill);
			GridSlot->SetVerticalAlignment(VAlign_Top);
		}
	}

	Scroll->SetScrollBarVisibility(ESlateVisibility::Visible);
	Scroll->SetConsumeMouseWheel(EConsumeMouseWheel::WhenScrollingPossible);
	Scroll->AddChild(Grid);
	if (UVerticalBoxSlot* ScrollSlot = Page->AddChildToVerticalBox(Scroll))
	{
		ScrollSlot->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
}

void UAstrosolInventoryWidget::RebuildRecipeGridIfNeeded()
{
	UAstrosolInventoryComponent* Inventory = GetInventory();
	const EAstrosolCraftTier CrafterTier = Inventory ? Inventory->GetCrafterTier() : EAstrosolCraftTier::Survival;
	if (!RecipeHost || CrafterTier == BuiltCrafterTier)
	{
		return;
	}

	RecipeHost->ClearChildren();
	SelectedRecipeSlot = INDEX_NONE;
	BuildRecipeGrid(RecipeHost);
}

void UAstrosolInventoryWidget::HandleCloseInventory()
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	if (!Character)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory close"),
			TEXT("UAstrosolInventoryWidget::HandleCloseInventory"),
			TEXT("Inventory close was clicked with no owner character"));
		return;
	}
	Character->CloseInventory();
}

void UAstrosolInventoryWidget::ShowCrafting()
{
	HideActionMenu();
	if (UAstrosolInventoryComponent* Inventory = GetInventory())
	{
		Inventory->ReturnHeld();
		RefreshHeld();
	}
	HoveredBackpackIndex = INDEX_NONE;
	bShowingCrafting = true;
	ClearInfoSelection();
	if (InventoryPage)
	{
		InventoryPage->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CraftingPage)
	{
		CraftingPage->SetVisibility(ESlateVisibility::Visible);
	}
	SetInfoWindowShown(ItemInfoPanel, false);
	SetInfoWindowShown(CraftInfoPanel, true);
	RefreshInventory();
}

void UAstrosolInventoryWidget::ShowInventory()
{
	HideActionMenu();
	bShowingCrafting = false;
	ClearInfoSelection();
	if (InventoryPage)
	{
		InventoryPage->SetVisibility(ESlateVisibility::Visible);
	}
	if (CraftingPage)
	{
		CraftingPage->SetVisibility(ESlateVisibility::Collapsed);
	}
	SetTransferShown(GetInventory() && GetInventory()->GetOpenContainer());
	SetInfoWindowShown(ItemInfoPanel, !bTransfer);
	SetInfoWindowShown(CraftInfoPanel, false);
	RefreshInventory();
}

int32 UAstrosolInventoryWidget::GetHoveredBackpackIndex() const
{
	if (FSlateApplication::IsInitialized())
	{
		const UAstrosolItemSlotWidget* Under = FindSlotAt(FSlateApplication::Get().GetCursorPos());
		return Under && Under->GetSlotKind() == EAstrosolSlotKind::Backpack ? Under->GetSlotIndex() : INDEX_NONE;
	}

	return HoveredBackpackIndex;
}

void UAstrosolInventoryWidget::HideActionMenu()
{
	ActionBackpackIndex = INDEX_NONE;
	if (ActionMenu)
	{
		ActionMenu->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UAstrosolInventoryWidget::ShowActionMenu(EAstrosolStackSide Side, int32 BackpackIndex, const FVector2D& ScreenPosition)
{
	ActionSide = Side;
	ActionBackpackIndex = BackpackIndex;
	if (!ActionMenu || !RootCanvas)
	{
		return;
	}

	ActionMenu->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* MenuSlot = Cast<UCanvasPanelSlot>(ActionMenu->Slot))
	{
		const FGeometry& RootGeometry = RootCanvas->GetCachedGeometry();
		FVector2D Local = RootGeometry.AbsoluteToLocal(ScreenPosition);
		MenuSlot->SetPosition(Local);
	}
}

EAstrosolItemId UAstrosolInventoryWidget::ItemIdForSlot(EAstrosolSlotKind Kind, int32 Index) const
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	if (!Inventory)
	{
		return EAstrosolItemId::None;
	}
	if (Kind == EAstrosolSlotKind::Backpack)
	{
		const TArray<FAstrosolItemStack>& Backpack = Inventory->GetBackpack();
		if (!Backpack.IsValidIndex(Index) || Backpack[Index].IsEmpty())
		{
			return EAstrosolItemId::None;
		}
		return Backpack[Index].Id;
	}
	if (Kind == EAstrosolSlotKind::Container)
	{
		return Inventory->GetStack(EAstrosolStackSide::Container, Index).Id;
	}
	if (Kind == EAstrosolSlotKind::Equipment)
	{
		if (Index == 0)
		{
			return Inventory->GetSuitSlot();
		}
		if (Index == 1)
		{
			return Inventory->GetConverterSlot();
		}
		return Inventory->GetUpgradeSlot(Index - 2);
	}
	return EAstrosolItemId::None;
}

void UAstrosolInventoryWidget::ClearInfoSelection()
{
	SelectedSlotIndex = INDEX_NONE;
	SelectedRecipeSlot = INDEX_NONE;
	RefreshInfoWindows();
	ApplySelectionHighlights();
}

void UAstrosolInventoryWidget::RefreshInfoWindows()
{
	auto FillWindow = [this](UBorder* Panel, UTextBlock* Name, UTextBlock* Blurb, const FString& Title, const FString& Body)
	{
		if (!Panel || !Name || !Blurb)
		{
			return;
		}
		const bool bFilled = !Title.IsEmpty();
		Panel->SetBrushColor(bFilled ? AstrosolInvUi::Panel : AstrosolInvUi::EmptyInfo);
		Name->SetText(FText::FromString(Title));
		Blurb->SetText(FText::FromString(Body));
		const bool bShowInventoryInfo = Panel == ItemInfoPanel && !bShowingCrafting && !bTransfer;
		const bool bShowCraftInfo = Panel == CraftInfoPanel && bShowingCrafting;
		SetInfoWindowShown(Panel, bShowInventoryInfo || bShowCraftInfo);
	};

	FString ItemTitle;
	FString ItemBody;
	if (!bShowingCrafting)
	{
		const EAstrosolItemId Id = InfoItemId();
		if (Id != EAstrosolItemId::None)
		{
			ItemTitle = AstrosolItems::DisplayName(Id);
			ItemBody = AstrosolItems::Blurb(Id);
		}
	}
	FillWindow(ItemInfoPanel, ItemInfoName, ItemInfoBlurb, ItemTitle, ItemBody);
	if (TransferInfoName && TransferInfoBlurb)
	{
		TransferInfoName->SetText(FText::FromString(ItemTitle));
		TransferInfoBlurb->SetText(FText::FromString(ItemBody));
	}

	FString RecipeTitle;
	FString RecipeBody;
	if (bShowingCrafting && VisibleRecipes.IsValidIndex(SelectedRecipeSlot))
	{
		if (const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(VisibleRecipes[SelectedRecipeSlot]))
		{
			RecipeTitle = Recipe->Title;
			RecipeBody = FString::Printf(TEXT("%s\n%s"), *Recipe->Blurb, *AstrosolCraft::IngredientLine(*Recipe));
		}
	}
	FillWindow(CraftInfoPanel, CraftInfoName, CraftInfoBlurb, RecipeTitle, RecipeBody);
}

void UAstrosolInventoryWidget::ApplySelectionHighlights()
{
	for (int32 Index = 0; Index < EquipSlots.Num(); ++Index)
	{
		if (EquipSlots[Index])
		{
			EquipSlots[Index]->SetHighlighted(
				!bShowingCrafting
				&& SelectedSlotKind == EAstrosolSlotKind::Equipment
				&& SelectedSlotIndex == Index);
		}
	}
	for (int32 Index = 0; Index < BackpackSlots.Num(); ++Index)
	{
		if (BackpackSlots[Index])
		{
			BackpackSlots[Index]->SetHighlighted(
				!bShowingCrafting
				&& SelectedSlotKind == EAstrosolSlotKind::Backpack
				&& SelectedSlotIndex == Index);
		}
	}
	for (const TArray<TObjectPtr<UAstrosolItemSlotWidget>>* Group : { &TransferBackpackSlots, &TransferEquipSlots, &ContainerSlots })
	{
		for (UAstrosolItemSlotWidget* Cell : *Group)
		{
			if (Cell)
			{
				Cell->SetHighlighted(Cell->GetSlotKind() == SelectedSlotKind && Cell->GetSlotIndex() == SelectedSlotIndex);
			}
		}
	}
	for (int32 Index = 0; Index < RecipeIconBorders.Num(); ++Index)
	{
		if (RecipeIconBorders[Index])
		{
			const bool bSelected = bShowingCrafting && SelectedRecipeSlot == Index;
			RecipeIconBorders[Index]->SetBrushColor(bSelected ? AstrosolInvUi::Gold : AstrosolInvUi::SlotEdge);
			RecipeIconBorders[Index]->SetPadding(FMargin(bSelected ? 3.0f : 2.0f));
		}
	}
}

void UAstrosolInventoryWidget::ShowItemInfo(EAstrosolItemId Id)
{
	if (Id == EAstrosolItemId::None)
	{
		ClearInfoSelection();
		return;
	}
	RefreshInfoWindows();
	ApplySelectionHighlights();
}

void UAstrosolInventoryWidget::ShowRecipeInfo(int32 RecipeSlot)
{
	SelectedRecipeSlot = RecipeSlot;
	SelectedSlotIndex = INDEX_NONE;
	RefreshInfoWindows();
	ApplySelectionHighlights();
}

void UAstrosolInventoryWidget::HandleRecipeClick(int32 RecipeSlot)
{
	HideActionMenu();
	ShowRecipeInfo(RecipeSlot);
}

void UAstrosolInventoryWidget::HandleUseAction()
{
	if (UAstrosolInventoryComponent* Inventory = GetInventory())
	{
		Inventory->UseStack(ActionSide, ActionBackpackIndex);
	}
	HideActionMenu();
	AfterStackChange(EAstrosolStackResult::Done, EAstrosolStackSide::Backpack);
}

FReply UAstrosolInventoryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	HideActionMenu();
	if (bShowingCrafting)
	{
		ClearInfoSelection();
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

int32 UAstrosolInventoryWidget::MaxCraftsForSlot(int32 RecipeSlot) const
{
	if (!VisibleRecipes.IsValidIndex(RecipeSlot))
	{
		return 0;
	}
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	return Inventory ? Inventory->GetMaxCrafts(VisibleRecipes[RecipeSlot]) : 0;
}

void UAstrosolInventoryWidget::SetCraftCount(int32 RecipeSlot, int32 NewCount, bool bManual)
{
	if (!CraftCounts.IsValidIndex(RecipeSlot))
	{
		return;
	}

	const int32 MaxCount = MaxCraftsForSlot(RecipeSlot);
	CraftCounts[RecipeSlot] = FMath::Clamp(NewCount, 0, MaxCount);
	if (bManual && CraftCountTouched.IsValidIndex(RecipeSlot))
	{
		CraftCountTouched[RecipeSlot] = 1;
	}
	if (RecipeCountTexts.IsValidIndex(RecipeSlot) && RecipeCountTexts[RecipeSlot])
	{
		RecipeCountTexts[RecipeSlot]->SetText(FText::FromString(FString::FromInt(CraftCounts[RecipeSlot])));
	}
}

void UAstrosolInventoryWidget::HandleCraftAction(int32 RecipeSlot, int32 Action)
{
	if (!VisibleRecipes.IsValidIndex(RecipeSlot) || !CraftCounts.IsValidIndex(RecipeSlot))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft action"),
			TEXT("UAstrosolInventoryWidget::HandleCraftAction"),
			TEXT("Craft control pointed at a recipe slot that is not on the grid"));
		return;
	}

	switch (Action)
	{
	case 0:
		SetCraftCount(RecipeSlot, 0, true);
		break;
	case 1:
		SetCraftCount(RecipeSlot, CraftCounts[RecipeSlot] - 1, true);
		break;
	case 2:
		SetCraftCount(RecipeSlot, CraftCounts[RecipeSlot] + 1, true);
		break;
	case 3:
		SetCraftCount(RecipeSlot, MaxCraftsForSlot(RecipeSlot), true);
		break;
	case 4:
		if (AAstrosolCharacter* Character = OwnerCharacter.Get())
		{
			if (UAstrosolInventoryComponent* Inventory = Character->GetInventory())
			{
				Inventory->QueueRecipe(VisibleRecipes[RecipeSlot], CraftCounts[RecipeSlot]);
			}
		}
		SetCraftCount(RecipeSlot, 0, true);
		RefreshInventory();
		break;
	default:
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft action"),
			TEXT("UAstrosolInventoryWidget::HandleCraftAction"),
			TEXT("Craft control used an unknown action"));
		break;
	}
}

void UAstrosolInventoryWidget::RefreshInventory()
{
	if (!bBuilt)
	{
		BuildInventory();
	}

	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	const UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Inventory)
	{
		return;
	}

	RebuildRecipeGridIfNeeded();

	if (bTransfer)
	{
		RefreshTransfer();
		RefreshInfoWindows();
		ApplySelectionHighlights();
		return;
	}

	if (IntegrityText && Stats)
	{
		IntegrityText->SetText(FText::FromString(FString::Printf(TEXT("Suit integrity %.0f%%"), Stats->GetSuitIntegrity())));
	}

	const EAstrosolItemId EquipIds[] = {
		Inventory->GetSuitSlot(),
		Inventory->GetConverterSlot(),
		Inventory->GetUpgradeSlot(0),
		Inventory->GetUpgradeSlot(1),
		Inventory->GetUpgradeSlot(2)
	};
	for (int32 Index = 0; Index < EquipSlots.Num(); ++Index)
	{
		if (EquipSlots[Index])
		{
			const EAstrosolItemId Id = EquipIds[Index];
			const bool bSelected = !bShowingCrafting
				&& SelectedSlotKind == EAstrosolSlotKind::Equipment
				&& SelectedSlotIndex == Index
				&& Id != EAstrosolItemId::None;
			EquipSlots[Index]->RefreshSlot(Id, Id == EAstrosolItemId::None ? 0 : 1, bSelected);
		}
	}

	const TArray<FAstrosolItemStack>& Backpack = Inventory->GetBackpack();
	for (int32 Index = 0; Index < BackpackSlots.Num(); ++Index)
	{
		const FAstrosolItemStack& Stack = Backpack.IsValidIndex(Index) ? Backpack[Index] : FAstrosolItemStack();
		if (BackpackSlots[Index])
		{
			const bool bSelected = !bShowingCrafting
				&& SelectedSlotKind == EAstrosolSlotKind::Backpack
				&& SelectedSlotIndex == Index
				&& !Stack.IsEmpty();
			BackpackSlots[Index]->RefreshSlot(Stack.IsEmpty() ? EAstrosolItemId::None : Stack.Id, Stack.Count, bSelected);
		}
	}

	if (CraftStatusText)
	{
		CraftStatusText->SetText(FText::FromString(Inventory->GetCraftStatus()));
	}

	const TArray<FAstrosolCraftJob>& Queue = Inventory->GetCraftQueue();
	for (int32 Index = 0; Index < QueueIcons.Num(); ++Index)
	{
		const EAstrosolRecipeId Shown = Queue.IsValidIndex(Index) ? Queue[Index].RecipeId : EAstrosolRecipeId::None;
		if (QueueShown.IsValidIndex(Index) && QueueShown[Index] != Shown)
		{
			QueueShown[Index] = Shown;
			FillRecipeIcon(QueueIcons[Index], Shown, AstrosolInvUi::QueueIcon);
		}
	}

	for (int32 RecipeIndex = 0; RecipeIndex < VisibleRecipes.Num(); ++RecipeIndex)
	{
		const int32 MaxCount = Inventory->GetMaxCrafts(VisibleRecipes[RecipeIndex]);
		if (CraftCounts.IsValidIndex(RecipeIndex) && LastCraftMax.IsValidIndex(RecipeIndex) && CraftCountTouched.IsValidIndex(RecipeIndex))
		{
			if (CraftCountTouched[RecipeIndex] == 0 && CraftCounts[RecipeIndex] == 0 && LastCraftMax[RecipeIndex] <= 0 && MaxCount > 0)
			{
				CraftCounts[RecipeIndex] = 1;
			}
			CraftCounts[RecipeIndex] = FMath::Clamp(CraftCounts[RecipeIndex], 0, MaxCount);
			LastCraftMax[RecipeIndex] = MaxCount;
			if (RecipeCountTexts.IsValidIndex(RecipeIndex) && RecipeCountTexts[RecipeIndex])
			{
				RecipeCountTexts[RecipeIndex]->SetText(FText::FromString(FString::FromInt(CraftCounts[RecipeIndex])));
			}
		}
	}

	RefreshInfoWindows();
	ApplySelectionHighlights();
}
