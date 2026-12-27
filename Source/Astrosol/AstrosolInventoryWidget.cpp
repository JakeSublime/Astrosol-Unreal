#include "AstrosolInventoryWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/UniformGridPanel.h"
#include "Components/UniformGridSlot.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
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

namespace AstrosolInvUi
{
	const FLinearColor Panel(0.03f, 0.035f, 0.04f, 0.94f);
	const FLinearColor Slot(0.05f, 0.055f, 0.06f, 1.0f);
	const FLinearColor SlotEdge(0.28f, 0.30f, 0.32f, 1.0f);
	const FLinearColor Text(0.86f, 0.88f, 0.86f, 1.0f);
	const FLinearColor Muted(0.58f, 0.60f, 0.58f, 1.0f);
	const FLinearColor Gold(0.86f, 0.68f, 0.22f, 1.0f);
	constexpr float CardWidth = 720.0f;
	constexpr float CardHeight = 820.0f;
	constexpr float Cell = 88.0f;
	constexpr float BackpackIcon = 68.0f;
	constexpr float EquipIcon = 72.0f;
	constexpr float QueueCell = 72.0f;
	constexpr float QueueIcon = 56.0f;
	constexpr float RecipeIcon = 40.0f;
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

UButton* UAstrosolInventoryWidget::MakeSlotButton(const FName& Name, UImage*& OutIcon, UTextBlock*& OutCount)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	UOverlay* Overlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
	USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	OutIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	OutCount = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Button || !Edge || !Frame || !Overlay || !IconSize || !OutIcon || !OutCount)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory slot"),
			TEXT("UAstrosolInventoryWidget::MakeSlotButton"),
			TEXT("Failed to create an inventory slot"));
		return nullptr;
	}

	FButtonStyle Style = Button->GetStyle();
	Style.Normal.DrawAs = ESlateBrushDrawType::NoDrawType;
	Style.Hovered.DrawAs = ESlateBrushDrawType::NoDrawType;
	Style.Pressed.DrawAs = ESlateBrushDrawType::NoDrawType;
	Style.Disabled.DrawAs = ESlateBrushDrawType::NoDrawType;
	Style.NormalPadding = FMargin(0.0f);
	Style.PressedPadding = FMargin(0.0f);
	Button->SetStyle(Style);

	Edge->SetBrushColor(AstrosolInvUi::SlotEdge);
	Edge->SetPadding(FMargin(1.0f));
	Edge->SetClipping(EWidgetClipping::ClipToBounds);
	Frame->SetBrushColor(AstrosolInvUi::Slot);
	Frame->SetPadding(FMargin(4.0f));
	Frame->SetClipping(EWidgetClipping::ClipToBounds);
	IconSize->SetWidthOverride(AstrosolInvUi::BackpackIcon);
	IconSize->SetHeightOverride(AstrosolInvUi::BackpackIcon);
	IconSize->SetContent(OutIcon);
	OutCount->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Text));
	FSlateFontInfo Font = OutCount->GetFont();
	Font.Size = 10;
	OutCount->SetFont(Font);
	if (UOverlaySlot* IconSlot = Overlay->AddChildToOverlay(IconSize))
	{
		IconSlot->SetHorizontalAlignment(HAlign_Center);
		IconSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UOverlaySlot* CountSlot = Overlay->AddChildToOverlay(OutCount))
	{
		CountSlot->SetHorizontalAlignment(HAlign_Right);
		CountSlot->SetVerticalAlignment(VAlign_Bottom);
		CountSlot->SetPadding(FMargin(0.0f, 0.0f, 2.0f, 1.0f));
	}
	Frame->SetContent(Overlay);
	Edge->SetContent(Frame);
	Button->SetContent(Edge);
	return Button;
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
	if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, AstrosolItems::IconPath(Id)))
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
			TEXT("AstrosolInventory icon"),
			TEXT("UAstrosolInventoryWidget::ApplyIcon"),
			FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(Id)));
		Icon->SetVisibility(ESlateVisibility::Hidden);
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
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(CardSize))
	{
		PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
	}

	UVerticalBox* Pages = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("Pages"));
	Panel->SetContent(Pages);

	InventoryPage = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("InventoryPage"));
	CraftingPage = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CraftingPage"));
	Pages->AddChildToVerticalBox(InventoryPage);
	Pages->AddChildToVerticalBox(CraftingPage);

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
		Hint->SetText(FText::FromString(TEXT("Drag to rearrange or equip. Press 1-9 to assign the hovered stack. Right-click a\nusable stack to use it, or a hotbar slot to clear it.")));
		Hint->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Muted));
		Hint->SetJustification(ETextJustify::Center);
		Hint->SetAutoWrapText(true);
		FSlateFontInfo Font = Hint->GetFont();
		Font.Size = 12;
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
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UBorder* Edge = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (!Column || !Size || !Edge || !Frame || !IconSize || !Icon || !Label)
		{
			continue;
		}
		Size->SetWidthOverride(AstrosolInvUi::Cell);
		Size->SetHeightOverride(AstrosolInvUi::Cell);
		Size->SetMinDesiredWidth(AstrosolInvUi::Cell);
		Size->SetMinDesiredHeight(AstrosolInvUi::Cell);
		Size->SetMaxDesiredWidth(AstrosolInvUi::Cell);
		Size->SetMaxDesiredHeight(AstrosolInvUi::Cell);
		Edge->SetBrushColor(AstrosolInvUi::SlotEdge);
		Edge->SetPadding(FMargin(1.0f));
		Edge->SetClipping(EWidgetClipping::ClipToBounds);
		Frame->SetBrushColor(AstrosolInvUi::Slot);
		Frame->SetPadding(FMargin(6.0f));
		Frame->SetClipping(EWidgetClipping::ClipToBounds);
		IconSize->SetWidthOverride(AstrosolInvUi::EquipIcon);
		IconSize->SetHeightOverride(AstrosolInvUi::EquipIcon);
		IconSize->SetContent(Icon);
		Frame->SetContent(IconSize);
		Edge->SetContent(Frame);
		Size->SetContent(Edge);
		Label->SetText(FText::FromString(EquipLabels[Index]));
		Label->SetColorAndOpacity(FSlateColor(AstrosolInvUi::Muted));
		Label->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = Label->GetFont();
		Font.Size = 12;
		Label->SetFont(Font);
		Column->AddChildToVerticalBox(Size);
		if (UVerticalBoxSlot* LabelSlot = Column->AddChildToVerticalBox(Label))
		{
			LabelSlot->SetHorizontalAlignment(HAlign_Center);
		}
		if (UHorizontalBoxSlot* EquipSlot = EquipRow->AddChildToHorizontalBox(Column))
		{
			EquipSlot->SetPadding(FMargin(4.0f, 6.0f));
		}
		EquipIcons.Add(Icon);
	}

	UUniformGridPanel* Grid = WidgetTree->ConstructWidget<UUniformGridPanel>(UUniformGridPanel::StaticClass(), TEXT("BackpackGrid"));
	if (UVerticalBoxSlot* GridBoxSlot = InventoryPage->AddChildToVerticalBox(Grid))
	{
		GridBoxSlot->SetHorizontalAlignment(HAlign_Center);
	}
	for (int32 Index = 0; Index < AstrosolItems::BackpackSlots; ++Index)
	{
		UImage* Icon = nullptr;
		UTextBlock* Count = nullptr;
		UButton* Button = MakeSlotButton(*FString::Printf(TEXT("Backpack%d"), Index), Icon, Count);
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		if (!Button || !Size)
		{
			continue;
		}
		Size->SetWidthOverride(AstrosolInvUi::Cell);
		Size->SetHeightOverride(AstrosolInvUi::Cell);
		Size->SetMinDesiredWidth(AstrosolInvUi::Cell);
		Size->SetMinDesiredHeight(AstrosolInvUi::Cell);
		Size->SetMaxDesiredWidth(AstrosolInvUi::Cell);
		Size->SetMaxDesiredHeight(AstrosolInvUi::Cell);
		Size->SetContent(Button);
		Button->OnHovered.AddDynamic(this, &UAstrosolInventoryWidget::HandleBackpackHovered);
		Button->OnUnhovered.AddDynamic(this, &UAstrosolInventoryWidget::HandleBackpackUnhovered);
		Button->OnClicked.AddDynamic(this, &UAstrosolInventoryWidget::HandleBackpackClicked);
		if (UUniformGridSlot* GridSlot = Grid->AddChildToUniformGrid(Size, Index / 6, Index % 6))
		{
			GridSlot->SetHorizontalAlignment(HAlign_Center);
			GridSlot->SetVerticalAlignment(VAlign_Center);
		}
		BackpackButtons.Add(Button);
		BackpackIcons.Add(Icon);
		BackpackCounts.Add(Count);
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
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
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
	}

	BuildRecipeGrid(CraftingPage);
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
	AstrosolCraft::RecipesForCrafter(CrafterTier, VisibleRecipes);
	CraftCounts.Init(0, VisibleRecipes.Num());
	LastCraftMax.Init(-1, VisibleRecipes.Num());
	CraftCountTouched.Init(0, VisibleRecipes.Num());
	RecipeCountTexts.Reset();
	CraftActions.Reset();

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
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		UHorizontalBox* Controls = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* CountText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		if (!Card || !Header || !IconSize || !Icon || !Title || !Controls || !CountText)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory recipe card"),
				TEXT("UAstrosolInventoryWidget::BuildRecipeGrid"),
				TEXT("Failed to create a crafting recipe card"));
			continue;
		}

		IconSize->SetWidthOverride(AstrosolInvUi::RecipeIcon);
		IconSize->SetHeightOverride(AstrosolInvUi::RecipeIcon);
		ApplyIcon(Icon, Recipe->DisplayId, AstrosolInvUi::RecipeIcon);
		IconSize->SetContent(Icon);
		Header->AddChildToHorizontalBox(IconSize);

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

	Scroll->AddChild(Grid);
	if (UVerticalBoxSlot* ScrollSlot = Page->AddChildToVerticalBox(Scroll))
	{
		ScrollSlot->SetPadding(FMargin(0.0f, 10.0f, 0.0f, 0.0f));
		ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
}

void UAstrosolInventoryWidget::ShowCrafting()
{
	bShowingCrafting = true;
	if (InventoryPage)
	{
		InventoryPage->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CraftingPage)
	{
		CraftingPage->SetVisibility(ESlateVisibility::Visible);
	}
	RefreshInventory();
}

void UAstrosolInventoryWidget::ShowInventory()
{
	bShowingCrafting = false;
	if (InventoryPage)
	{
		InventoryPage->SetVisibility(ESlateVisibility::Visible);
	}
	if (CraftingPage)
	{
		CraftingPage->SetVisibility(ESlateVisibility::Collapsed);
	}
	RefreshInventory();
}

void UAstrosolInventoryWidget::HandleBackpackHovered()
{
	HoveredBackpackIndex = INDEX_NONE;
	for (int32 Index = 0; Index < BackpackButtons.Num(); ++Index)
	{
		if (BackpackButtons[Index] && BackpackButtons[Index]->IsHovered())
		{
			HoveredBackpackIndex = Index;
			break;
		}
	}
}

void UAstrosolInventoryWidget::HandleBackpackUnhovered()
{
	HandleBackpackHovered();
}

void UAstrosolInventoryWidget::HandleBackpackClicked()
{
	HandleBackpackHovered();
	if (HoveredBackpackIndex == INDEX_NONE)
	{
		return;
	}
	if (SelectedBackpackIndex != INDEX_NONE && SelectedBackpackIndex != HoveredBackpackIndex)
	{
		if (AAstrosolCharacter* Character = OwnerCharacter.Get())
		{
			if (UAstrosolInventoryComponent* Inventory = Character->GetInventory())
			{
				Inventory->SwapBackpackSlots(SelectedBackpackIndex, HoveredBackpackIndex);
			}
		}
		SelectedBackpackIndex = INDEX_NONE;
		RefreshInventory();
		return;
	}
	SelectedBackpackIndex = HoveredBackpackIndex;
}

FReply UAstrosolInventoryWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		HandleBackpackHovered();
		if (HoveredBackpackIndex != INDEX_NONE)
		{
			if (AAstrosolCharacter* Character = OwnerCharacter.Get())
			{
				if (UAstrosolInventoryComponent* Inventory = Character->GetInventory())
				{
					Inventory->UseBackpackItem(HoveredBackpackIndex);
					RefreshInventory();
					return FReply::Handled();
				}
			}
		}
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
	for (int32 Index = 0; Index < EquipIcons.Num(); ++Index)
	{
		ApplyIcon(EquipIcons[Index], EquipIds[Index], AstrosolInvUi::EquipIcon);
	}

	const TArray<FAstrosolItemStack>& Backpack = Inventory->GetBackpack();
	for (int32 Index = 0; Index < BackpackIcons.Num(); ++Index)
	{
		const FAstrosolItemStack& Stack = Backpack.IsValidIndex(Index) ? Backpack[Index] : FAstrosolItemStack();
		ApplyIcon(BackpackIcons[Index], Stack.IsEmpty() ? EAstrosolItemId::None : Stack.Id, AstrosolInvUi::BackpackIcon);
		if (BackpackCounts.IsValidIndex(Index) && BackpackCounts[Index])
		{
			BackpackCounts[Index]->SetText(Stack.IsEmpty() || Stack.Count <= 0
				? FText::GetEmpty()
				: FText::FromString(FString::FromInt(Stack.Count)));
		}
	}

	if (CraftStatusText)
	{
		CraftStatusText->SetText(FText::FromString(Inventory->GetCraftStatus()));
	}

	const TArray<FAstrosolCraftJob>& Queue = Inventory->GetCraftQueue();
	for (int32 Index = 0; Index < QueueIcons.Num(); ++Index)
	{
		ApplyIcon(QueueIcons[Index], Queue.IsValidIndex(Index) ? Queue[Index].OutputId : EAstrosolItemId::None, AstrosolInvUi::QueueIcon);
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
}
