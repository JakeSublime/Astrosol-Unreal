#include "AstrosolInventoryWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolMachine.h"
#include "AstrosolHudWidget.h"
#include "AstrosolSurvivalComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Components/WrapBox.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"

#include "Styling/SlateTypes.h"


namespace AstrosolScreenUi
{
	constexpr float ScrollRoom = 12.0f;
	constexpr int32 RecipeColumns = 7;
	const TCHAR* CategoryOrder[] = { TEXT("Survival"), TEXT("Materials"), TEXT("Power"), TEXT("Deployables") };

	int32 CategoryRank(const FString& Name)
	{
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(CategoryOrder); ++Index)
		{
			if (Name.Equals(CategoryOrder[Index], ESearchCase::IgnoreCase)) return Index;
		}
		return UE_ARRAY_COUNT(CategoryOrder);
	}

	FString Or(const FString& Value, const TCHAR* Fallback) { return Value.IsEmpty() ? FString(Fallback) : Value; }

	bool Grows(const FAstrosolUiBlock& Block)
	{
		return Block.Type == TEXT("recipes") || Block.Type == TEXT("details") || Block.Type == TEXT("tabs");
	}

	UClass* FindCustomClass(const FString& Name)
	{
		if (Name.StartsWith(TEXT("/Game/")))
		{
			FString Path = Name;
			if (!Path.Contains(TEXT("."))) Path += TEXT(".") + FPaths::GetBaseFilename(Path);
			if (!Path.EndsWith(TEXT("_C"))) Path += TEXT("_C");
			return LoadClass<UAstrosolUiCustomScreen>(nullptr, *Path);
		}
		FString Path = Name.StartsWith(TEXT("/Script/")) ? Name : TEXT("/Script/Astrosol.") + Name;
		UClass* Found = FindObject<UClass>(nullptr, *Path);
		if (!Found && Name.StartsWith(TEXT("U"))) Found = FindObject<UClass>(nullptr, *(TEXT("/Script/Astrosol.") + Name.RightChop(1)));
		return Found && Found->IsChildOf(UAstrosolUiCustomScreen::StaticClass()) && !Found->HasAnyClassFlags(CLASS_Abstract) ? Found : nullptr;
	}
}

void UAstrosolInventoryWidget::SetOwnerCharacter(AAstrosolCharacter* InCharacter)
{
	using namespace AstrosolUi;
	OwnerCharacter = InCharacter;
	if (!RootCanvas && WidgetTree)
	{
		RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("InventoryRoot"));
		WidgetTree->RootWidget = RootCanvas;
	}
}

void UAstrosolInventoryWidget::NativeConstruct()
{
	using namespace AstrosolUi;
	Super::NativeConstruct();
	SetIsFocusable(false);
}

void UAstrosolInventoryWidget::BuildScreen()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !WidgetTree) return;
	const FAstrosolUiTheme& T = Theme();
	Settings = FAstrosolInventorySettings::Load();

	if (!RootCanvas) return;
	RootCanvas->ClearChildren();
	Grids.Reset(); Scrolls.Reset(); Live.Reset(); Tabs.Reset(); Tiles.Reset(); QueueTiles.Reset(); Ingredients.Reset();
	FrameRoot = nullptr; StatusText = TierText = NoRecipes = QueueCount = QueueStatus = AmountText = HeldCountText = nullptr;
	SearchField = nullptr; CraftableToggle = CraftButton = UseButton = nullptr;
	TabRow = nullptr; RecipeWrap = nullptr; RecipeScroll = nullptr; QueueBar = nullptr; Details = nullptr; ActionMenu = nullptr;
	bDetailsBuilt = false;
	HoverIndex = ActionIndex = PinnedIndex = INDEX_NONE;
	PinnedItem = EAstrosolItemId::None;

	UAstrosolContainerComponent* Container = Inventory->GetOpenContainer();
	AAstrosolMachine* Machine = Inventory->GetOpenMachine();
	bTransfer = Container != nullptr;
	const FName Key = Machine ? Machine->GetUiKey()
		: (Container ? Container->GetUiKey() : AstrosolItems::PieceKey(Inventory->GetSuitSlot()));
	const FString Fallback = Machine
		? (Machine->IsCrafter() ? TEXT("machine_crafter") : (Container ? TEXT("machine_fuel") : TEXT("machine_status")))
		: (Container ? TEXT("storage") : TEXT("crafter"));
	Screen = Resolve(Key, Fallback);
	if (Screen.bCustom)
	{
		if (UClass* Class = AstrosolScreenUi::FindCustomClass(Screen.CustomWidget))
		{
			CustomScreen = CreateWidget<UAstrosolUiCustomScreen>(GetOwningPlayer(), Class);
		}
		if (CustomScreen)
		{
			UCanvasPanelSlot* S = RootCanvas->AddChildToCanvas(CustomScreen);
			S->SetAnchors(FAnchors(0, 0, 1, 1));
			S->SetOffsets(FMargin(0.0f));
			CustomScreen->ScreenOpened(OwnerCharacter, Container ? static_cast<UObject*>(Container) : Inventory);
			return;
		}
		AstrosolLogFailure(TEXT("AstrosolUi custom screen"), TEXT("UAstrosolInventoryWidget::BuildScreen"),
			FString::Printf(TEXT("%s: '%s' is not a UAstrosolUiCustomScreen"), *Key.ToString(), *Screen.CustomWidget));
		Screen = Resolve(NAME_None, Fallback);
	}
	Kit = FAstrosolUiKit(WidgetTree, Screen.Accent);

	UBorder* Backdrop = Kit.Make<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0, 0, 0, T.BackdropOpacity));
	UCanvasPanelSlot* BackSlot = RootCanvas->AddChildToCanvas(Backdrop);
	BackSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BackSlot->SetOffsets(FMargin(0.0f));

	UVerticalBox* Whole = Kit.Make<UVerticalBox>();

	// Header.
	UHorizontalBox* Header = Kit.Make<UHorizontalBox>();
	Add(Header, Kit.Sized(Kit.Panel(nullptr, Box(Kit.Accent, FLinearColor::Transparent, 0, 1), FMargin(0.0f)), 3, 22), FMargin(0, 0, 12, 0));
	const FString Title = !Screen.Title.IsEmpty() ? Screen.Title : (Container ? Container->GetTitle() : FString(TEXT("Inventory")));
	UTextBlock* TitleText = Kit.Text(Title.ToUpper(), T.TitleSize, T.Text);
	TitleText->SetFont(Font(T.TitleSize, EAstrosolFont::Bold, 60));
	Add(Header, TitleText);
	bTierSubtitle = Screen.Subtitle == TEXT("{tier}");
	TierText = Kit.Text(Screen.Subtitle.ToUpper(), T.SmallSize, Kit.Accent);
	TierText->SetFont(Font(T.SmallSize, EAstrosolFont::Bold, 60));
	UBorder* Badge = Kit.Panel(TierText, Box(Alpha(Kit.Accent, 0.12f), Alpha(Kit.Accent, 0.6f), 1), FMargin(8, 2));
	Show(Badge, !Screen.Subtitle.IsEmpty());
	Add(Header, Badge, FMargin(14, 0, 0, 0));
	StatusText = Kit.Text(TEXT(""), T.BodySize, T.Warning, EAstrosolFont::Medium);
	StatusText->SetJustification(ETextJustify::Right);
	Add(Header, StatusText, FMargin(16, 0), true);
	Add(Header, Kit.Button(TEXT(""), EAstrosolButtonLook::Quiet, [this]() { if (OwnerCharacter) OwnerCharacter->CloseInventory(); }, TEXT("Close")));
	Add(Whole, Header, FMargin(0, 0, 0, 12));
	Add(Whole, Kit.Divider(), FMargin(0, 0, 0, 18));

	// Columns.
	UHorizontalBox* Columns = Kit.Make<UHorizontalBox>();
	const TArray<FAstrosolUiBlock>* Regions[] = { &Screen.Left, &Screen.Middle, &Screen.Right };
	bool bFirst = true;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		if (Regions[Index]->Num() == 0) continue;
		if (!bFirst) Add(Columns, Kit.Divider(true), FMargin(T.ColumnGap, 0), false, VAlign_Fill);
		bFirst = false;
		Add(Columns, BuildColumn(*Regions[Index], Index == 2 ? T.DetailsWidth : 320.0f), FMargin(0.0f), false, VAlign_Fill);
	}
	Add(Whole, Kit.Sized(Columns, 0, T.BodyHeight));

	// Footer.
	Add(Whole, Kit.Divider(), FMargin(0, 18, 0, 10));
	UTextBlock* Hint = Kit.Note(HintText());
	Hint->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	// A tiny desired width keeps the hint from widening the frame.
	UHorizontalBox* Footer = Kit.Make<UHorizontalBox>();
	Add(Footer, Kit.Sized(Hint, 1), FMargin(0.0f), true);
	Add(Whole, Footer);

	FrameRoot = Kit.Frame(Whole, FMargin(T.Padding, T.Padding * 0.8f, T.Padding, T.Padding * 0.6f));
	UScaleBox* Fit = Kit.Make<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	Fit->SetStretchDirection(EStretchDirection::DownOnly);
	Fit->SetContent(FrameRoot);
	Fit->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	UCanvasPanelSlot* FitSlot = RootCanvas->AddChildToCanvas(Fit);
	FitSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	FitSlot->SetOffsets(FMargin(24, 24, 24, T.BottomReserve));

	ActionMenu = Kit.Panel(Kit.Button(TEXT("Use"), EAstrosolButtonLook::Normal, [this]()
	{
		if (UAstrosolInventoryComponent* Inv = GetInventory()) Inv->UseStack(ActionSide, ActionIndex);
		HideActionMenu();
		AfterStackChange(EAstrosolStackResult::Done, EAstrosolStackSide::Backpack);
	}), PanelBrush(1.0f), FMargin(4.0f));
	ActionMenu->SetVisibility(ESlateVisibility::Collapsed);
	UCanvasPanelSlot* MenuSlot = RootCanvas->AddChildToCanvas(ActionMenu);
	MenuSlot->SetAutoSize(true);
	MenuSlot->SetZOrder(10);
}

float UAstrosolInventoryWidget::BlockWidth(const FAstrosolUiBlock& Block) const
{
	using namespace AstrosolUi;
	using namespace AstrosolScreenUi;
	const FAstrosolUiTheme& T = Theme();
	if (Block.Width > 0) return Block.Width;
	if (Block.Type == TEXT("grid"))
	{
		const int32 Columns = Block.Columns > 0 ? Block.Columns : AstrosolItems::BackpackColumns;
		const UAstrosolContainerComponent* Container = GetInventory()->GetOpenContainer();
		const int32 Count = Block.Bind == TEXT("container") ? (Container ? Container->GetSlots().Num() : 0) : AstrosolItems::BackpackSlots;
		const bool bScrolls = FMath::DivideAndRoundUp(Count, Columns) > (Block.MaxRows > 0 ? Block.MaxRows : 5);
		return T.GridWidth(Columns) + (bScrolls ? ScrollRoom : 0.0f);
	}
	if (Block.Type == TEXT("equipment")) return T.GridWidth(2 + AstrosolItems::UpgradeSlots);
	if (Block.Type == TEXT("recipes")) return T.GridWidth(Block.Columns > 0 ? Block.Columns : RecipeColumns) + ScrollRoom;
	if (Block.Type == TEXT("details")) return T.DetailsWidth;
	float Widest = 0;
	for (const FAstrosolUiBlock& Child : Block.Children) Widest = FMath::Max(Widest, BlockWidth(Child));
	return Widest;
}

UWidget* UAstrosolInventoryWidget::BuildColumn(const TArray<FAstrosolUiBlock>& Blocks, float DefaultWidth)
{
	using namespace AstrosolUi;
	float Width = 0;
	for (const FAstrosolUiBlock& Block : Blocks) Width = FMath::Max(Width, BlockWidth(Block));
	if (Width <= 0) Width = DefaultWidth;
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		if (UWidget* Made = BuildBlock(Blocks[Index], Width))
		{
			Add(Column, Made, FMargin(0, Index > 0 ? 16.0f : 0.0f, 0, 0), AstrosolScreenUi::Grows(Blocks[Index]));
		}
	}
	USizeBox* Size = Kit.Sized(Column, Width);
	Size->SetClipping(EWidgetClipping::ClipToBounds);
	return Size;
}

UWidget* UAstrosolInventoryWidget::BuildBlock(const FAstrosolUiBlock& Block, float Width)
{
	using namespace AstrosolUi;
	if (Block.Type == TEXT("grid")) return BuildGrid(Block);
	if (Block.Type == TEXT("equipment")) return BuildEquipment(Block);
	if (Block.Type == TEXT("transfer")) return BuildTransfer();
	if (Block.Type == TEXT("recipes")) return BuildRecipes(Block, Width);
	if (Block.Type == TEXT("queue")) return BuildQueue(Block, Width);
	if (Block.Type == TEXT("tabs")) return BuildTabs(Block, Width);
	if (Block.Type == TEXT("heading")) return Kit.Heading(Block.Label);
	if (Block.Type == TEXT("text"))
	{
		UTextBlock* Label = Kit.Text(Block.Label, Theme().BodySize, Theme().Muted);
		Label->SetAutoWrapText(true);
		if (!Block.Bind.IsEmpty())
		{
			const FString Bind = Block.Bind;
			Live.Add([this, Bind, Label]()
			{
				FString Value;
				if (AstrosolUiData::ReadText(Bind, OwnerCharacter, Value))
				{
					SetText(Label, Value);
				}
			});
		}
		return Label;
	}
	if (Block.Type == TEXT("details"))
	{
		UVerticalBox* Column = Kit.Make<UVerticalBox>();
		Add(Column, Kit.Heading(AstrosolScreenUi::Or(Block.Label, TEXT("Details"))), FMargin(0, 0, 0, 12));
		Details = Kit.Make<UVerticalBox>();
		Add(Column, Details, FMargin(0.0f), true);
		return Column;
	}
	return BuildLive(Block);
}

UAstrosolItemSlotWidget* UAstrosolInventoryWidget::MakeCell(EAstrosolSlotKind Kind, int32 Index, const FString& Ghost)
{
	using namespace AstrosolUi;
	UAstrosolItemSlotWidget* Cell = CreateWidget<UAstrosolItemSlotWidget>(this, UAstrosolItemSlotWidget::StaticClass());
	Cell->SetupSlot(this, Kind, Index, Kit.Accent, Ghost);
	return Cell;
}

UWidget* UAstrosolInventoryWidget::BuildGrid(const FAstrosolUiBlock& Block)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	const bool bContainer = Block.Bind == TEXT("container");
	const UAstrosolContainerComponent* Container = GetInventory()->GetOpenContainer();
	if (bContainer && !Container)
	{
		AstrosolLogFailure(TEXT("AstrosolUi grid"), TEXT("UAstrosolInventoryWidget::BuildGrid"), TEXT("A container grid needs an open container"));
		return nullptr;
	}
	const int32 Count = bContainer ? Container->GetSlots().Num() : AstrosolItems::BackpackSlots;
	const int32 Columns = Block.Columns > 0 ? Block.Columns : AstrosolItems::BackpackColumns;
	const int32 MaxRows = Block.MaxRows > 0 ? Block.MaxRows : 5;
	const int32 Rows = FMath::DivideAndRoundUp(Count, Columns);

	FGrid Grid;
	Grid.Kind = bContainer ? EAstrosolSlotKind::Container : EAstrosolSlotKind::Backpack;
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	Add(Column, Kit.HeaderRow(AstrosolScreenUi::Or(Block.Label, bContainer ? TEXT("Storage") : TEXT("Backpack")), Grid.Count), FMargin(0, 0, 0, 10));
	UWrapBox* Wrap = Kit.Make<UWrapBox>();
	Wrap->SetInnerSlotPadding(FVector2D(T.SlotGap, T.SlotGap));
	Wrap->SetExplicitWrapSize(true);
	Wrap->SetWrapSize(T.GridWidth(Columns) + 1);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UAstrosolItemSlotWidget* Cell = MakeCell(Grid.Kind, Index);
		Grid.Cells.Add(Cell);
		Wrap->AddChildToWrapBox(Cell);
	}
	if (Rows > MaxRows)
	{
		UScrollBox* Scroll = Kit.Scroll(Wrap);
		Scrolls.Add(Scroll);
		Grid.Clip = Scroll;
		Add(Column, Kit.Sized(Scroll, T.GridWidth(Columns) + AstrosolScreenUi::ScrollRoom, T.GridWidth(MaxRows)), FMargin(0.0f), false, HAlign_Left);
	}
	else
	{
		Add(Column, Wrap, FMargin(0.0f), false, HAlign_Left);
	}
	Grids.Add(MoveTemp(Grid));
	return Column;
}

UWidget* UAstrosolInventoryWidget::BuildEquipment(const FAstrosolUiBlock& Block)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	FGrid Grid;
	Grid.Kind = EAstrosolSlotKind::Equipment;
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	UTextBlock* Integrity = nullptr;
	Add(Column, Kit.HeaderRow(AstrosolScreenUi::Or(Block.Label, TEXT("Equipment")), Integrity), FMargin(0, 0, 0, 10));

	UHorizontalBox* Row = Kit.Make<UHorizontalBox>();
	for (int32 Index = 0; Index < 2 + AstrosolItems::UpgradeSlots; ++Index)
	{
		const TCHAR* Name = Index == 0 ? TEXT("Suit") : (Index == 1 ? TEXT("Converter") : TEXT("Upgrade"));
		UAstrosolItemSlotWidget* Cell = MakeCell(EAstrosolSlotKind::Equipment, Index, Name);
		Grid.Cells.Add(Cell);
		UVerticalBox* One = Kit.Make<UVerticalBox>();
		Add(One, Cell, FMargin(0.0f), false, HAlign_Center);
		Add(One, Kit.Note(Name), FMargin(0, 3, 0, 0), false, HAlign_Center);
		Add(Row, One, FMargin(Index > 0 ? T.SlotGap : 0.0f, 0, 0, 0));
	}
	Add(Column, Row, FMargin(0.0f), false, HAlign_Left);

	UProgressBar* Bar = Kit.Bar(Kit.Accent);
	Add(Column, Kit.Sized(Bar, 0, 3), FMargin(0, 10, 0, 0));
	Live.Add([this, Bar, Integrity]()
	{
		const UAstrosolSurvivalComponent* Stats = OwnerCharacter ? OwnerCharacter->GetSurvival() : nullptr;
		if (!Stats) return;
		const float Value = Stats->GetSuitIntegrity();
		Bar->SetPercent(Value / 100.0f);
		Bar->SetFillColorAndOpacity(Value <= 20 ? Theme().Danger : (Value <= 40 ? Theme().Warning : Kit.Accent));
		SetText(Integrity, FString::Printf(TEXT("Integrity %.0f%%"), Value));
	});
	Grids.Add(MoveTemp(Grid));
	return Column;
}

UWidget* UAstrosolInventoryWidget::BuildTransfer()
{
	using namespace AstrosolUi;
	UHorizontalBox* Row = Kit.Make<UHorizontalBox>();
	Add(Row, Kit.Button(TEXT("Take all"), EAstrosolButtonLook::Primary, [this]() { MoveAll(EAstrosolStackSide::Container); }, TEXT("ArrowLeft")), FMargin(0, 0, 8, 0), true);
	Add(Row, Kit.Button(TEXT("Store all"), EAstrosolButtonLook::Normal, [this]() { MoveAll(EAstrosolStackSide::Backpack); }, TEXT("ArrowRight")), FMargin(0.0f), true, VAlign_Fill);
	return Row;
}

UWidget* UAstrosolInventoryWidget::BuildLive(const FAstrosolUiBlock& Block)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	const FString Bind = Block.Bind;
	const FString Action = Block.Action;
	const FString Unit = Block.Unit;
	const float Max = Block.Max;
	auto Press = [this, Action]()
	{
		if (Action == TEXT("take_all")) { MoveAll(EAstrosolStackSide::Container); return; }
		if (Action == TEXT("store_all")) { MoveAll(EAstrosolStackSide::Backpack); return; }
		AstrosolUiData::Run(Action, OwnerCharacter);
		if (IsListening()) RefreshInventory();
	};
	if (Block.Type == TEXT("button"))
	{
		return Kit.Button(Block.Label, EAstrosolButtonLook::Normal, Press);
	}

	UHorizontalBox* Row = Kit.Make<UHorizontalBox>();
	Add(Row, Kit.Text(Block.Label, T.BodySize, T.Muted), FMargin(0, 0, 12, 0), true);
	UTextBlock* Value = Kit.Number(TEXT(""));

	if (Block.Type == TEXT("switch"))
	{
		UBorder* Knob = Kit.Panel(nullptr, Box(FLinearColor::White, FLinearColor::Transparent, 0, 2), FMargin(0.0f));
		UOverlay* Track = Kit.Make<UOverlay>();
		UOverlaySlot* KnobSlot = Layer(Track, Kit.Sized(Knob, 14, 14), HAlign_Left, VAlign_Center, FMargin(3.0f));
		UBorder* Back = Kit.Panel(Track, Box(T.Slot, T.Line, 1), FMargin(0.0f));
		Add(Row, Value, FMargin(0, 0, 10, 0));
		Add(Row, Kit.Tile(Kit.Sized(Back, 40, 20), Press));
		Live.Add([this, Bind, Value, Knob, KnobSlot, Back]()
		{
			float V = 0;
			AstrosolUiData::Read(Bind, OwnerCharacter, V);
			const bool bOn = V > 0.5f;
			const FString Want = bOn ? TEXT("ON") : TEXT("OFF");
			if (Value->GetText().ToString() == Want) return;
			SetText(Value, Want);
			KnobSlot->SetHorizontalAlignment(bOn ? HAlign_Right : HAlign_Left);
			Knob->SetBrush(Box(bOn ? Kit.Accent : Theme().Muted, FLinearColor::Transparent, 0, 2));
			Back->SetBrush(Box(bOn ? Mix(Theme().Slot, Kit.Accent, 0.2f) : Theme().Slot, bOn ? Kit.Accent : Theme().Line, 1));
		});
		return Row;
	}

	Add(Row, Value);
	UProgressBar* Bar = nullptr;
	UWidget* Out = Row;
	if (Block.Type == TEXT("progress") || Block.Type == TEXT("gauge"))
	{
		const bool bGauge = Block.Type == TEXT("gauge");
		Bar = Kit.Bar(Kit.Accent);
		UVerticalBox* Column = Kit.Make<UVerticalBox>();
		Add(Column, Row, FMargin(0, 0, 0, 6));
		Add(Column, Kit.Sized(Bar, 0, bGauge ? 10.0f : 4.0f));
		Out = bGauge ? static_cast<UWidget*>(Kit.Panel(Column, Box(Alpha(T.Raised, 0.6f), Alpha(T.Line, 0.6f), 1), FMargin(12, 10))) : Column;
	}
	const bool bGauge = Block.Type == TEXT("gauge");
	Live.Add([this, Bind, Unit, Max, Value, Bar, bGauge]()
	{
		float V = 0;
		AstrosolUiData::Read(Bind, OwnerCharacter, V);
		SetText(Value, (FMath::Abs(V) < 10 && !FMath::IsNearlyEqual(V, FMath::RoundToFloat(V)) ? FString::Printf(TEXT("%.1f"), V) : FString::Printf(TEXT("%.0f"), V)) + Unit);
		if (Bar)
		{
			const float Share = FMath::Clamp(V / Max, 0.0f, 1.0f);
			Bar->SetPercent(Share);
			// A gauge warns when its supply runs low.
			if (bGauge) Bar->SetFillColorAndOpacity(Share <= 0.15f ? Theme().Danger : (Share <= 0.3f ? Theme().Warning : Kit.Accent));
		}
	});
	return Out;
}

UWidget* UAstrosolInventoryWidget::BuildTabs(const FAstrosolUiBlock& Block, float Width)
{
	using namespace AstrosolUi;
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	UWrapBox* Row = Kit.Make<UWrapBox>();
	Row->SetInnerSlotPadding(FVector2D(4, 4));
	UWidgetSwitcher* Pages = Kit.Make<UWidgetSwitcher>();
	TSharedRef<TArray<UAstrosolUiButton*>> Buttons = MakeShared<TArray<UAstrosolUiButton*>>();
	for (int32 Index = 0; Index < Block.Children.Num(); ++Index)
	{
		UAstrosolUiButton* Tab = Kit.Button(Block.Children[Index].Label, Index == 0 ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, [this, Pages, Buttons, Index]()
		{
			Pages->SetActiveWidgetIndex(Index);
			for (int32 Other = 0; Other < Buttons->Num(); ++Other)
			{
				(*Buttons)[Other]->SetLook(Other == Index ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, Kit.Accent);
			}
		});
		Buttons->Add(Tab);
		Row->AddChildToWrapBox(Tab);
		Pages->AddChild(BuildColumn(Block.Children[Index].Children, Width));
	}
	Add(Column, Row, FMargin(0, 0, 0, 12));
	Add(Column, Pages, FMargin(0.0f), true);
	return Column;
}

// ---------------------------------------------------------------- Crafting

UWidget* UAstrosolInventoryWidget::BuildRecipes(const FAstrosolUiBlock& Block, float Width)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	UTextBlock* Unused = nullptr;
	Add(Column, Kit.HeaderRow(AstrosolScreenUi::Or(Block.Label, TEXT("Crafting")), Unused), FMargin(0, 0, 0, 10));

	const FName Station = GetInventory() ? GetInventory()->GetCraftStation() : FName(TEXT("suit"));
	const bool bSuitStations = Station == FName(TEXT("suit")) || Station == FName(TEXT("retort"));
	if (bSuitStations)
	{
		UHorizontalBox* StationRow = Kit.Make<UHorizontalBox>();
		CrafterStationButton = Kit.Button(TEXT("Crafter"), EAstrosolButtonLook::Selected, [this]()
		{
			SelectCraftStation(FName(TEXT("suit")));
		});
		RetortStationButton = Kit.Button(TEXT("Retort"), EAstrosolButtonLook::Quiet, [this]()
		{
			SelectCraftStation(FName(TEXT("retort")));
		});
		Add(StationRow, CrafterStationButton, FMargin(0, 0, 8, 0), false, VAlign_Fill);
		Add(StationRow, RetortStationButton, FMargin(0.0f), false, VAlign_Fill);
		Add(Column, StationRow, FMargin(0, 0, 0, 10), false, HAlign_Left);
	}
	else
	{
		CrafterStationButton = nullptr;
		RetortStationButton = nullptr;
	}

	UHorizontalBox* Filters = Kit.Make<UHorizontalBox>();
	SearchField = Kit.Make<UEditableTextBox>();
	StyleField(SearchField, T.BodySize, Kit.Accent);
	SearchField->SetHintText(FText::FromString(TEXT("Search recipes")));
	SearchField->SetRevertTextOnEscape(false);
	SearchField->SetClearKeyboardFocusOnCommit(true);
	SearchField->SetText(FText::FromString(Search));
	SearchField->OnTextChanged.AddDynamic(this, &UAstrosolInventoryWidget::HandleSearchChanged);
	Add(Filters, SearchField, FMargin(0, 0, 8, 0), true, VAlign_Fill);
	CraftableToggle = Kit.Button(TEXT("Craftable only"), bCraftableOnly ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, [this]()
	{
		bCraftableOnly = !bCraftableOnly;
		CraftableToggle->SetLook(bCraftableOnly ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, Kit.Accent);
		RefreshRecipes();
	});
	Add(Filters, CraftableToggle, FMargin(0.0f), false, VAlign_Fill);
	Add(Column, Filters, FMargin(0, 0, 0, 10));

	TabRow = Kit.Make<UHorizontalBox>();
	Add(Column, TabRow, FMargin(0, 0, 0, 12), false, HAlign_Left);

	RecipeWrap = Kit.Make<UWrapBox>();
	RecipeWrap->SetInnerSlotPadding(FVector2D(T.SlotGap, T.SlotGap));
	RecipeWrap->SetExplicitWrapSize(true);
	RecipeWrap->SetWrapSize(Width - AstrosolScreenUi::ScrollRoom + 1);
	UVerticalBox* List = Kit.Make<UVerticalBox>();
	NoRecipes = Kit.Text(TEXT("No recipes match."), T.BodySize, T.Muted);
	Add(List, NoRecipes, FMargin(0, 12, 0, 0));
	Add(List, RecipeWrap, FMargin(0.0f), false, HAlign_Left);
	RecipeScroll = Kit.Scroll(List);
	Scrolls.Add(RecipeScroll);
	Add(Column, RecipeScroll, FMargin(0.0f), true);
	FillRecipes();
	return Column;
}

void UAstrosolInventoryWidget::FillRecipes()
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	TabRow->ClearChildren();
	RecipeWrap->ClearChildren();
	Tabs.Reset();
	Tiles.Reset();
	BuiltTier = GetInventory()->GetCrafterTier();
	BuiltStation = GetInventory()->GetCraftStation();
	if (CrafterStationButton)
	{
		CrafterStationButton->SetLook(BuiltStation != FName(TEXT("retort")) ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, Kit.Accent);
	}
	if (RetortStationButton)
	{
		RetortStationButton->SetLook(BuiltStation == FName(TEXT("retort")) ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, Kit.Accent);
	}
	TArray<EAstrosolRecipeId> Ids;
	AstrosolCraft::RecipesForCrafter(BuiltTier, Ids, BuiltStation);

	TArray<FString> Categories;
	TSet<FName> Groups;
	for (EAstrosolRecipeId Id : Ids)
	{
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Id);
		if (!Recipe) continue;
		if (!Recipe->Group.IsNone())
		{
			if (Groups.Contains(Recipe->Group)) continue;
			Groups.Add(Recipe->Group);
		}
		FRecipeTile Tile;
		Tile.Id = Id;
		Tile.Category = Recipe->Category;
		Tile.Search = Recipe->Title + TEXT(" ") + Recipe->Category;
		for (EAstrosolRecipeId Option : AstrosolCraft::OptionsFor(Id, BuiltTier, BuiltStation))
		{
			const FAstrosolCraftRecipe* Way = AstrosolCraft::FindRecipe(Option);
			if (!Way) continue;
			for (const FAstrosolCraftAmount& Out : Way->Outputs) Tile.Search += FString(TEXT(" ")) + AstrosolItems::DisplayName(Out.Id);
			if (!Recipe->Group.IsNone())
			{
				for (const FAstrosolCraftAmount& In : Way->Inputs) Tile.Search += FString(TEXT(" ")) + AstrosolItems::DisplayName(In.Id);
			}
		}
		if (!Tile.Category.IsEmpty()) Categories.AddUnique(Tile.Category);

		UOverlay* Stack = Kit.Make<UOverlay>();
		UCanvasPanel* Icons = Kit.Make<UCanvasPanel>();
		FillRecipeIcon(WidgetTree, Icons, Id, T.IconSize());
		Tile.Icon = Kit.Sized(Icons, T.IconSize(), T.IconSize());
		Layer(Stack, Tile.Icon, HAlign_Center, VAlign_Center);
		Tile.Count = Kit.Number(TEXT(""));
		Tile.Count->SetShadowOffset(FVector2D(1, 1));
		Tile.Count->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.9f));
		Layer(Stack, Tile.Count, HAlign_Right, VAlign_Bottom, FMargin(0, 0, 5, 2));
		Tile.Button = Kit.Tile(Stack, [this, Id]() { SelectRecipe(Id); });
		Tile.Button->SetToolTipText(FText::FromString(Recipe->Title));
		Tile.Root = Kit.Sized(Tile.Button, T.SlotSize, T.SlotSize);
		RecipeWrap->AddChildToWrapBox(Tile.Root);
		Tiles.Add(MoveTemp(Tile));
	}

	// Only categories that have a recipe get a tab.
	Categories.Sort([](const FString& A, const FString& B)
	{
		const int32 RA = AstrosolScreenUi::CategoryRank(A), RB = AstrosolScreenUi::CategoryRank(B);
		return RA != RB ? RA < RB : A < B;
	});
	if (!Categories.Contains(Category)) Category.Reset();
	Categories.Insert(FString(), 0);
	for (const FString& Name : Categories)
	{
		UAstrosolUiButton* Tab = Kit.Button(AstrosolScreenUi::Or(Name, TEXT("All")), EAstrosolButtonLook::Quiet, [this, Name]()
		{
			Category = Name;
			RecipeScroll->ScrollToStart();
			RefreshRecipes();
		});
		Add(TabRow, Tab, FMargin(0, 0, 4, 0));
		Tabs.Emplace(Name, Tab);
	}
	if (!Ids.Contains(SelectedRecipe)) SelectedRecipe = EAstrosolRecipeId::None;
}

void UAstrosolInventoryWidget::HandleSearchChanged(const FText& Text)
{
	using namespace AstrosolUi;
	Search = Text.ToString().TrimStartAndEnd();
	if (RecipeScroll) RecipeScroll->ScrollToStart();
	RefreshRecipes();
}

void UAstrosolInventoryWidget::SelectCraftStation(FName Station)
{
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory)
	{
		return;
	}
	Inventory->SetCraftStation(Station);
	SelectedRecipe = EAstrosolRecipeId::None;
	FillRecipes();
	RefreshRecipes();
	RefreshDetails();
}

void UAstrosolInventoryWidget::SelectRecipe(EAstrosolRecipeId Id)
{
	using namespace AstrosolUi;
	HideActionMenu();
	const bool bSame = SelectedRecipe == Id || (SelectedRecipe != EAstrosolRecipeId::None && AstrosolCraft::OptionsFor(Id, BuiltTier, BuiltStation).Contains(SelectedRecipe));
	if (!bSame || !bOptionChosen)
	{
		if (!bSame) CraftAmount = 1;
		bOptionChosen = false;
		SelectedRecipe = AutoOption(Id);
	}
	PinnedItem = EAstrosolItemId::None;
	PinnedIndex = INDEX_NONE;
	RefreshRecipes();
	RefreshDetails();
}

EAstrosolRecipeId UAstrosolInventoryWidget::AutoOption(EAstrosolRecipeId Id) const
{
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory) return Id;
	const TArray<EAstrosolRecipeId> Options = AstrosolCraft::OptionsFor(Id, BuiltTier, BuiltStation);
	for (EAstrosolRecipeId Option : Options)
	{
		if (Inventory->GetMaxCrafts(Option) > 0) return Option;
	}
	return Options.Num() > 0 ? Options[0] : Id;
}

void UAstrosolInventoryWidget::ChooseOption(EAstrosolRecipeId Id)
{
	// Clicking the chosen option again goes back to using any of them.
	bOptionChosen = !(bOptionChosen && SelectedRecipe == Id);
	SelectedRecipe = bOptionChosen ? Id : AutoOption(Id);
	bDetailsBuilt = false;
	RefreshDetails();
}

void UAstrosolInventoryWidget::RefreshRecipes()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !RecipeWrap) return;
	if (Inventory->GetCrafterTier() != BuiltTier || Inventory->GetCraftStation() != BuiltStation) FillRecipes();
	for (const auto& Tab : Tabs)
	{
		Tab.Value->SetLook(Tab.Key == Category ? EAstrosolButtonLook::Selected : EAstrosolButtonLook::Quiet, Kit.Accent);
	}
	int32 Visible = 0;
	for (FRecipeTile& Tile : Tiles)
	{
		const int32 Max = Inventory->PlanGroupCrafts(Tile.Id).Num();
		const bool bShow = (Category.IsEmpty() || Tile.Category == Category)
			&& (!bCraftableOnly || Max > 0)
			&& (Search.IsEmpty() || Tile.Search.Contains(Search));
		Show(Tile.Root, bShow);
		if (!bShow) continue;
		++Visible;
		Tile.Icon->SetRenderOpacity(Max > 0 ? 1.0f : 0.3f);
		SetText(Tile.Count, Max > 0 ? FString::FromInt(Max) : FString());
		const bool bPicked = Tile.Id == SelectedRecipe || (SelectedRecipe != EAstrosolRecipeId::None && AstrosolCraft::OptionsFor(Tile.Id, BuiltTier, BuiltStation).Contains(SelectedRecipe));
		Tile.Button->SetLook(bPicked ? EAstrosolButtonLook::TileSelected : EAstrosolButtonLook::Tile, Kit.Accent);
	}
	Show(NoRecipes, Visible == 0);
}

UWidget* UAstrosolInventoryWidget::BuildQueue(const FAstrosolUiBlock& Block, float Width)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	Add(Column, Kit.Divider(), FMargin(0, 0, 0, 14));
	Add(Column, Kit.HeaderRow(AstrosolScreenUi::Or(Block.Label, TEXT("Queue")), QueueCount), FMargin(0, 0, 0, 8));
	QueueStatus = Kit.Body(TEXT(""));
	QueueStatus->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
	Add(Column, QueueStatus, FMargin(0, 0, 0, 6));
	QueueBar = Kit.Bar(Kit.Accent);
	Add(Column, Kit.Sized(QueueBar, 0, 4), FMargin(0, 0, 0, 10));

	const int32 Count = AstrosolItems::CraftQueueSlots;
	const float Size = FMath::FloorToFloat(FMath::Min(T.SlotSize, (Width - T.SlotGap * (Count - 1)) / Count));
	UHorizontalBox* Row = Kit.Make<UHorizontalBox>();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FQueueTile Tile;
		Tile.Icon = Kit.Make<UCanvasPanel>();
		UOverlay* Stack = Kit.Make<UOverlay>();
		Layer(Stack, Kit.Sized(Tile.Icon, Size * T.IconShare, Size * T.IconShare), HAlign_Center, VAlign_Center);
		Tile.Button = Kit.Tile(Stack, [this, Index]()
		{
			UAstrosolInventoryComponent* Inventory = GetInventory();
			if (!Inventory || !Inventory->GetCraftQueue().IsValidIndex(Index)) return;
			if (Inventory->CancelQueuedJob(Index)) SetText(StatusText, TEXT(""));
			else SetText(StatusText, TEXT("That craft has already started"));
			RefreshInventory();
		});
		Add(Row, Kit.Sized(Tile.Button, Size, Size), FMargin(Index > 0 ? T.SlotGap : 0.0f, 0, 0, 0));
		QueueTiles.Add(Tile);
	}
	Add(Column, Row, FMargin(0.0f), false, HAlign_Left);
	return Column;
}

void UAstrosolInventoryWidget::RefreshQueue()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !QueueBar) return;
	const TArray<FAstrosolCraftJob>& Queue = Inventory->GetCraftQueue();
	SetText(QueueCount, FString::Printf(TEXT("%d / %d"), Queue.Num(), AstrosolItems::CraftQueueSlots));
	FString Status = TEXT("Idle");
	if (Queue.Num() > 0)
	{
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Queue[0].RecipeId);
		const FString Name = Recipe ? Recipe->Title : FString();
		Status = Queue[0].bStarted ? FString::Printf(TEXT("%s   %.1f s"), *Name, FMath::Max(Queue[0].RemainingSeconds, 0.0f)) : Name + TEXT("   waiting");
	}
	SetText(QueueStatus, Status);
	QueueStatus->SetColorAndOpacity(FSlateColor(Queue.Num() > 0 ? Theme().Text : Theme().Muted));
	QueueBar->SetPercent(Inventory->GetCraftProgress());
	for (int32 Index = 0; Index < QueueTiles.Num(); ++Index)
	{
		FQueueTile& Tile = QueueTiles[Index];
		const bool bHas = Queue.IsValidIndex(Index);
		const EAstrosolRecipeId Id = bHas ? Queue[Index].RecipeId : EAstrosolRecipeId::None;
		const bool bRunning = bHas && Queue[Index].bStarted;
		if (Tile.Shown != Id)
		{
			Tile.Shown = Id;
			const USizeBox* Size = Cast<USizeBox>(Tile.Icon->GetParent());
			FillRecipeIcon(WidgetTree, Tile.Icon, Id, Size ? Size->GetWidthOverride() : 40.0f);
		}
		const FAstrosolCraftRecipe* Recipe = bHas ? AstrosolCraft::FindRecipe(Id) : nullptr;
		const FString Tip = !Recipe ? FString() : Recipe->Title + (bRunning ? TEXT(" (in progress)") : TEXT(" (click to cancel)"));
		if (Tile.Button->GetToolTipText().ToString() != Tip) Tile.Button->SetToolTipText(FText::FromString(Tip));
		Tile.Button->SetLook(bRunning ? EAstrosolButtonLook::TileSelected : EAstrosolButtonLook::Tile, Kit.Accent);
	}
}

// ---------------------------------------------------------------- Details

void UAstrosolInventoryWidget::RefreshDetails()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !Details) return;
	const FAstrosolUiTheme& T = Theme();

	EAstrosolItemId Item = Inventory->IsHolding() ? Inventory->GetHeld().Id
		: (HoverIndex != INDEX_NONE ? ItemIdForSlot(HoverKind, HoverIndex) : EAstrosolItemId::None);
	if (PinnedIndex != INDEX_NONE && Inventory->GetStack(PinnedSide, PinnedIndex).Id != PinnedItem)
	{
		PinnedIndex = INDEX_NONE;
		PinnedItem = EAstrosolItemId::None;
	}
	if (Item == EAstrosolItemId::None) Item = PinnedItem;
	if (SelectedRecipe != EAstrosolRecipeId::None && !bOptionChosen && Inventory->GetMaxCrafts(SelectedRecipe) == 0) SelectedRecipe = AutoOption(SelectedRecipe);
	const EAstrosolRecipeId RecipeId = Item == EAstrosolItemId::None && RecipeWrap ? SelectedRecipe : EAstrosolRecipeId::None;

	if (!bDetailsBuilt || Item != ShownItem || RecipeId != ShownRecipe)
	{
		bDetailsBuilt = true;
		ShownItem = Item;
		ShownRecipe = RecipeId;
		Details->ClearChildren();
		Ingredients.Reset();
		AmountText = HeldCountText = nullptr;
		CraftButton = UseButton = nullptr;
		if (Item != EAstrosolItemId::None) BuildItemDetails(Item);
		else if (RecipeId != EAstrosolRecipeId::None) BuildRecipeDetails(RecipeId);
		else
		{
			UTextBlock* Empty = Kit.Text(RecipeWrap ? TEXT("Point at an item or select a recipe.") : TEXT("Point at an item to see its details."), T.BodySize, Alpha(T.Muted, 0.7f));
			Empty->SetAutoWrapText(true);
			Add(Details, Empty, FMargin(0, 8, 0, 0));
		}
	}

	for (FGrid& Grid : Grids)
	{
		for (UAstrosolItemSlotWidget* Cell : Grid.Cells)
		{
			const bool bSide = (Grid.Kind == EAstrosolSlotKind::Backpack && PinnedSide == EAstrosolStackSide::Backpack)
				|| (Grid.Kind == EAstrosolSlotKind::Container && PinnedSide == EAstrosolStackSide::Container);
			Cell->SetHighlighted(bSide && Cell->GetSlotIndex() == PinnedIndex && PinnedItem != EAstrosolItemId::None && Cell->GetItemId() == PinnedItem);
		}
	}

	if (HeldCountText)
	{
		SetText(HeldCountText, FString::Printf(TEXT("%d in backpack"), Inventory->CountItem(Item)));
		const bool bCanUse = UseButton && !Inventory->IsHolding() && Item == PinnedItem && PinnedIndex != INDEX_NONE
			&& Inventory->GetStack(PinnedSide, PinnedIndex).Id == Item && Inventory->CanUseStack(PinnedSide, PinnedIndex)
			&& (PinnedSide == EAstrosolStackSide::Backpack || Settings.bUseFromContainer);
		Show(UseButton, bCanUse, ESlateVisibility::Visible);
	}
	if (CraftButton)
	{
		const TArray<EAstrosolRecipeId> Plan = Inventory->PlanGroupCrafts(RecipeId, bOptionChosen);
		const int32 Max = Plan.Num();
		CraftAmount = FMath::Clamp(CraftAmount, 1, FMath::Max(Max, 1));
		for (const FIngredient& Need : Ingredients)
		{
			const int32 Have = Inventory->CountItem(Need.Id);
			int32 Times = 0;
			for (int32 Index = 0; Index < FMath::Min(CraftAmount, Max); ++Index) Times += Plan[Index] == Need.Option ? 1 : 0;
			const int32 Total = Need.Need * FMath::Max(Times, 1);
			SetText(Need.Count, FString::Printf(TEXT("%d / %d"), Have, Total));
			Need.Count->SetColorAndOpacity(FSlateColor(Have >= Total ? T.Text : T.Danger));
			Need.Name->SetColorAndOpacity(FSlateColor(Have >= Total ? T.Text : T.Muted));
		}
		SetText(AmountText, FString::FromInt(CraftAmount));
		CraftButton->SetIsEnabled(Max > 0);
		const bool bQueueFull = Inventory->GetCraftQueue().Num() >= AstrosolItems::CraftQueueSlots;
		SetText(CraftButton->GetLabel(), Max > 0 ? FString::Printf(TEXT("Craft %d"), CraftAmount) : FString(bQueueFull ? TEXT("Queue full") : TEXT("Missing ingredients")));
		CraftButton->GetLabel()->SetColorAndOpacity(FSlateColor(Max > 0 ? T.Text : T.Muted));
	}
}

void UAstrosolInventoryWidget::BuildItemDetails(EAstrosolItemId Id)
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	UHorizontalBox* Top = Kit.Make<UHorizontalBox>();
	UOverlay* Stack = Kit.Make<UOverlay>();
	Layer(Stack, Kit.ItemIcon(Id, T.IconSize()), HAlign_Center, VAlign_Center);
	Add(Top, Kit.Sized(Kit.Panel(Stack, SlotBrush(false, Kit.Accent), FMargin(0.0f)), T.SlotSize, T.SlotSize), FMargin(0, 0, 14, 0));
	UVerticalBox* Names = Kit.Make<UVerticalBox>();
	UTextBlock* Name = Kit.Text(AstrosolItems::DisplayName(Id), T.TitleSize - 2, T.Text, EAstrosolFont::Bold);
	Name->SetAutoWrapText(true);
	Add(Names, Name);
	HeldCountText = Kit.Number(TEXT(""));
	HeldCountText->SetColorAndOpacity(FSlateColor(T.Muted));
	Add(Names, HeldCountText, FMargin(0, 4, 0, 0));
	Add(Top, Names, FMargin(0.0f), true);
	Add(Details, Top, FMargin(0, 0, 0, 16));

	UTextBlock* Blurb = Kit.Text(AstrosolItems::Blurb(Id), T.BodySize, T.Muted);
	Blurb->SetAutoWrapText(true);
	Blurb->SetLineHeightPercentage(1.15f);
	UScrollBox* Scroll = Kit.Scroll(Blurb);
	Scrolls.RemoveAll([](const TObjectPtr<UScrollBox>& S) { return !IsValid(S.Get()) || !S->GetParent(); });
	Scrolls.Add(Scroll);
	Add(Details, Scroll, FMargin(0.0f), true);
	if (AstrosolItems::IsConsumable(Id))
	{
		UseButton = Kit.Button(TEXT("Use"), EAstrosolButtonLook::Primary, [this]()
		{
			if (UAstrosolInventoryComponent* Inv = GetInventory()) Inv->UseStack(PinnedSide, PinnedIndex);
			AfterStackChange(EAstrosolStackResult::Done, EAstrosolStackSide::Backpack);
		});
		Add(Details, UseButton, FMargin(0, 12, 0, 0));
	}
}

void UAstrosolInventoryWidget::BuildRecipeDetails(EAstrosolRecipeId Id)
{
	using namespace AstrosolUi;
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Id);
	if (!Recipe) return;
	const FAstrosolUiTheme& T = Theme();
	UHorizontalBox* Top = Kit.Make<UHorizontalBox>();
	UCanvasPanel* Icons = Kit.Make<UCanvasPanel>();
	FillRecipeIcon(WidgetTree, Icons, Id, T.IconSize());
	UOverlay* Stack = Kit.Make<UOverlay>();
	Layer(Stack, Kit.Sized(Icons, T.IconSize(), T.IconSize()), HAlign_Center, VAlign_Center);
	Add(Top, Kit.Sized(Kit.Panel(Stack, SlotBrush(false, Kit.Accent), FMargin(0.0f)), T.SlotSize, T.SlotSize), FMargin(0, 0, 14, 0));
	UVerticalBox* Names = Kit.Make<UVerticalBox>();
	UTextBlock* Name = Kit.Text(Recipe->Title, T.TitleSize - 2, T.Text, EAstrosolFont::Bold);
	Name->SetAutoWrapText(true);
	Add(Names, Name);
	UTextBlock* Meta = Kit.Number(FString::Printf(TEXT("%s  %.0f s"), *TierName(Recipe->Tier), Recipe->Seconds));
	Meta->SetColorAndOpacity(FSlateColor(T.Muted));
	Add(Names, Meta, FMargin(0, 4, 0, 0));
	Add(Top, Names, FMargin(0.0f), true);
	Add(Details, Top, FMargin(0, 0, 0, 14));

	UVerticalBox* List = Kit.Make<UVerticalBox>();
	UVerticalBox* Into = List;
	auto MakeRow = [&](EAstrosolItemId Item, UTextBlock*& OutName, UTextBlock*& OutCount)
	{
		UHorizontalBox* Row = Kit.Make<UHorizontalBox>();
		Add(Row, Kit.ItemIcon(Item, 28), FMargin(0, 0, 10, 0));
		OutName = Kit.Body(AstrosolItems::DisplayName(Item));
		OutName->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
		Add(Row, OutName, FMargin(0, 0, 8, 0), true);
		OutCount = Kit.Number(TEXT(""));
		Add(Row, OutCount);
		Add(Into, Kit.Panel(Row, Box(Alpha(T.Slot, 0.7f)), FMargin(8, 4)), FMargin(0, 0, 0, 4));
	};
	Add(List, Kit.Heading(TEXT("Produces")), FMargin(0, 0, 0, 6));
	for (const FAstrosolCraftAmount& Out : Recipe->Outputs)
	{
		UTextBlock *N, *C;
		MakeRow(Out.Id, N, C);
		SetText(C, FString::Printf(TEXT("x%d"), Out.Count));
	}
	Add(List, Kit.Heading(TEXT("Requires")), FMargin(0, 12, 0, 6));
	auto AddNeeds = [&](const FAstrosolCraftRecipe& Way)
	{
		for (const FAstrosolCraftAmount& In : Way.Inputs)
		{
			FIngredient Need;
			Need.Id = In.Id;
			Need.Need = In.Count;
			Need.Option = Way.Id;
			MakeRow(In.Id, Need.Name, Need.Count);
			Ingredients.Add(Need);
		}
	};
	const TArray<EAstrosolRecipeId> Options = AstrosolCraft::OptionsFor(Id, BuiltTier, BuiltStation);
	if (Options.Num() <= 1)
	{
		AddNeeds(*Recipe);
	}
	else
	{
		for (int32 Index = 0; Index < Options.Num(); ++Index)
		{
			const EAstrosolRecipeId Option = Options[Index];
			const FAstrosolCraftRecipe* Way = AstrosolCraft::FindRecipe(Option);
			if (!Way) continue;
			if (Index > 0)
			{
				UHorizontalBox* OrRow = Kit.Make<UHorizontalBox>();
				Add(OrRow, Kit.Divider(), FMargin(0.0f), true);
				Add(OrRow, Kit.Text(TEXT("or"), T.BodySize, T.Muted, EAstrosolFont::Medium), FMargin(10, 0));
				Add(OrRow, Kit.Divider(), FMargin(0.0f), true);
				Add(List, OrRow, FMargin(0, 4));
			}
			Into = Kit.Make<UVerticalBox>();
			AddNeeds(*Way);
			const int32 Makes = Way->Outputs.Num() > 0 ? Way->Outputs[0].Count : 0;
			const int32 Shown = Recipe->Outputs.Num() > 0 ? Recipe->Outputs[0].Count : 0;
			if (Makes != Shown || !FMath::IsNearlyEqual(Way->Seconds, Recipe->Seconds))
			{
				UTextBlock* Extra = Kit.Number(FString::Printf(TEXT("Makes %d in %.0f s"), Makes, Way->Seconds));
				Extra->SetColorAndOpacity(FSlateColor(T.Muted));
				Add(Into, Extra, FMargin(4, 0, 0, 4));
			}
			UAstrosolUiButton* Pick = Kit.Tile(Into, [this, Option]() { ChooseOption(Option); }, FMargin(4, 4, 4, 0));
			Pick->SetLook(Option == Id ? EAstrosolButtonLook::TileSelected : EAstrosolButtonLook::Tile, Kit.Accent);
			Add(List, Pick);
			Into = List;
		}
		UTextBlock* Hint = Kit.Note(bOptionChosen ? TEXT("Using only the chosen option. Click it again to use any.") : TEXT("Uses any option you have. Click one to use only that."));
		Hint->SetAutoWrapText(true);
		Add(List, Hint, FMargin(0, 6, 0, 0));
	}
	UTextBlock* Blurb = Kit.Text(Recipe->Blurb, T.BodySize, T.Muted);
	Blurb->SetAutoWrapText(true);
	Blurb->SetLineHeightPercentage(1.15f);
	Add(List, Blurb, FMargin(0, 12, 0, 0));
	UScrollBox* Scroll = Kit.Scroll(List);
	Scrolls.RemoveAll([](const TObjectPtr<UScrollBox>& S) { return !IsValid(S.Get()) || !S->GetParent(); });
	Scrolls.Add(Scroll);
	Add(Details, Scroll, FMargin(0.0f), true);

	UHorizontalBox* Amount = Kit.Make<UHorizontalBox>();
	Add(Amount, Kit.Button(TEXT("-"), EAstrosolButtonLook::Normal, [this]() { ChangeAmount(-1); }), FMargin(0.0f), false, VAlign_Fill);
	AmountText = Kit.Text(TEXT("1"), T.BodySize + 1, T.Text, EAstrosolFont::Numbers);
	AmountText->SetJustification(ETextJustify::Center);
	Add(Amount, AmountText, FMargin(0.0f), true);
	Add(Amount, Kit.Button(TEXT("+"), EAstrosolButtonLook::Normal, [this]() { ChangeAmount(1); }), FMargin(0, 0, 6, 0), false, VAlign_Fill);
	Add(Amount, Kit.Button(TEXT("Max"), EAstrosolButtonLook::Normal, [this]() { ChangeAmount(1000); }), FMargin(0.0f), false, VAlign_Fill);
	Add(Details, Amount, FMargin(0, 12, 0, 8));
	CraftButton = Kit.Button(TEXT("Craft"), EAstrosolButtonLook::Primary, [this]() { CraftSelected(); });
	Add(Details, CraftButton);
}

void UAstrosolInventoryWidget::ChangeAmount(int32 Delta)
{
	using namespace AstrosolUi;
	CraftAmount = FMath::Max(1, CraftAmount + Delta);
	RefreshDetails();
}

void UAstrosolInventoryWidget::CraftSelected()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || SelectedRecipe == EAstrosolRecipeId::None) return;
	const TArray<EAstrosolRecipeId> Plan = Inventory->PlanGroupCrafts(SelectedRecipe, bOptionChosen);
	bool bQueued = false;
	for (int32 Index = 0; Index < FMath::Min(CraftAmount, Plan.Num()); ++Index) bQueued |= Inventory->QueueRecipe(Plan[Index], 1);
	if (bQueued)
	{
		CraftAmount = 1;
		SetText(StatusText, TEXT(""));
	}
	RefreshInventory();
}

// ---------------------------------------------------------------- Refresh

void UAstrosolInventoryWidget::RefreshInventory()
{
	using namespace AstrosolUi;
	UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory || !FrameRoot) return;
	if (bTierSubtitle) SetText(TierText, TierName(Inventory->GetCrafterTier()).ToUpper());

	const UAstrosolContainerComponent* Container = Inventory->GetOpenContainer();
	for (FGrid& Grid : Grids)
	{
		if (Grid.Kind == EAstrosolSlotKind::Equipment)
		{
			for (UAstrosolItemSlotWidget* Cell : Grid.Cells) Cell->RefreshSlot(ItemIdForSlot(Grid.Kind, Cell->GetSlotIndex()), 1);
			continue;
		}
		if (Grid.Kind == EAstrosolSlotKind::Container && !Container) continue;
		const TArray<FAstrosolItemStack>& Stacks = Grid.Kind == EAstrosolSlotKind::Container ? Container->GetSlots() : Inventory->GetBackpack();
		int32 Used = 0;
		for (UAstrosolItemSlotWidget* Cell : Grid.Cells)
		{
			const int32 Index = Cell->GetSlotIndex();
			const bool bFull = Stacks.IsValidIndex(Index) && !Stacks[Index].IsEmpty();
			Used += bFull ? 1 : 0;
			Cell->RefreshSlot(bFull ? Stacks[Index].Id : EAstrosolItemId::None, bFull ? Stacks[Index].Count : 0);
		}
		SetText(Grid.Count, FString::Printf(TEXT("%d / %d"), Used, Grid.Cells.Num()));
	}
	for (const TFunction<void()>& Update : Live) Update();
	RefreshRecipes();
	RefreshQueue();
	RefreshDetails();
}

EAstrosolItemId UAstrosolInventoryWidget::ItemIdForSlot(EAstrosolSlotKind Kind, int32 Index) const
{
	using namespace AstrosolUi;
	const UAstrosolInventoryComponent* Inventory = GetInventory();
	if (!Inventory) return EAstrosolItemId::None;
	switch (Kind)
	{
	case EAstrosolSlotKind::Backpack: return Inventory->GetStack(EAstrosolStackSide::Backpack, Index).Id;
	case EAstrosolSlotKind::Container: return Inventory->GetStack(EAstrosolStackSide::Container, Index).Id;
	case EAstrosolSlotKind::Equipment:
		return Index == 0 ? Inventory->GetSuitSlot() : (Index == 1 ? Inventory->GetConverterSlot() : Inventory->GetUpgradeSlot(Index - 2));
	default: return EAstrosolItemId::None;
	}
}

void UAstrosolInventoryWidget::ShowActionMenu(EAstrosolStackSide Side, int32 Index, const FVector2D& ScreenPosition)
{
	using namespace AstrosolUi;
	if (!ActionMenu) return;
	ActionSide = Side;
	ActionIndex = Index;
	ActionMenu->SetVisibility(ESlateVisibility::Visible);
	if (UCanvasPanelSlot* S = Cast<UCanvasPanelSlot>(ActionMenu->Slot))
	{
		S->SetPosition(RootCanvas->GetCachedGeometry().AbsoluteToLocal(ScreenPosition));
	}
}

void UAstrosolInventoryWidget::HideActionMenu()
{
	using namespace AstrosolUi;
	ActionIndex = INDEX_NONE;
	Show(ActionMenu, false);
}

bool UAstrosolInventoryWidget::IsTyping() const
{
	using namespace AstrosolUi;
	return SearchField && SearchField->HasKeyboardFocus();
}

void UAstrosolInventoryWidget::LeaveSearch()
{
	using namespace AstrosolUi;
	if (IsTyping() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}
