#include "AstrosolCheatWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolDevTools.h"
#include "AstrosolDropPod.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolUiIcons.h"
#include "AstrosolUi.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Engine/Texture2D.h"
#include "Misc/DefaultValueHelper.h"
#include "Styling/SlateTypes.h"
#include "String/LexFromString.h"

namespace AstrosolCheatUi
{
	FLinearColor Panel, Text, Muted, Gold, Field, Row, RowSelected;
	void LoadTheme()
	{
		const FAstrosolUiTheme& T = AstrosolUi::Theme();
		Panel = T.Panel; Text = T.Text; Muted = T.Muted; Gold = T.Accent;
		Field = T.Slot; Row = T.Raised; RowSelected = AstrosolUi::Mix(T.Slot, T.Accent, 0.25f);
	}
	constexpr float LabelWidth = 108.0f;
	constexpr float FieldWidth = 72.0f;
	constexpr float ButtonWidth = 62.0f;
	constexpr float PanelWidth = 720.0f;
	constexpr float PanelHeight = 640.0f;
	constexpr float PanelLeft = 16.0f;
	constexpr float PanelTop = 40.0f;
	constexpr float ItemIcon = 28.0f;
	constexpr float ItemListHeight = 220.0f;
	constexpr int32 TabCount = 4;
	int32 LastTab = 0;

	const TCHAR* TabName(int32 Index)
	{
		switch (Index)
		{
		case 0: return TEXT("Stats");
		case 1: return TEXT("Player");
		case 2: return TEXT("World");
		case 3: return TEXT("Debug");
		default: return TEXT("");
		}
	}

	const TCHAR* CrafterName(int32 Tier)
	{
		switch (Tier)
		{
		case 0: return TEXT("Survival");
		case 1: return TEXT("Basic");
		case 2: return TEXT("Intermediate");
		case 3: return TEXT("Advanced");
		case 4: return TEXT("Ultimate");
		default: return TEXT("");
		}
	}

	const float SkySpeeds[] = { 0.0f, 1.0f, 10.0f, 60.0f };
	const TCHAR* SkySpeedNames[] = { TEXT("Pause"), TEXT("1x"), TEXT("10x"), TEXT("60x") };
	const float GameSpeeds[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
	const TCHAR* GameSpeedNames[] = { TEXT("0.25x"), TEXT("0.5x"), TEXT("1x"), TEXT("2x"), TEXT("4x") };
	const int32 QuickAmounts[] = { 1, 10, 50, 100 };
}

void UAstrosolCheatStatBinder::HandlePauseChanged(bool bIsChecked)
{
	if (UAstrosolCheatWidget* Widget = OwnerWidget.Get())
	{
		Widget->ApplyPause(StatIndex, bIsChecked);
	}
}

void UAstrosolCheatStatBinder::HandleRefill()
{
	if (UAstrosolCheatWidget* Widget = OwnerWidget.Get())
	{
		Widget->ApplyRefill(StatIndex);
	}
}

void UAstrosolCheatStatBinder::HandleEmpty()
{
	if (UAstrosolCheatWidget* Widget = OwnerWidget.Get())
	{
		Widget->ApplyEmpty(StatIndex);
	}
}

void UAstrosolCheatStatBinder::HandleTextCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType != ETextCommit::OnEnter && CommitType != ETextCommit::OnUserMovedFocus)
	{
		return;
	}
	if (UAstrosolCheatWidget* Widget = OwnerWidget.Get())
	{
		Widget->ApplyStatText(StatIndex, Text.ToString());
	}
}

void UAstrosolCheatBind::HandleClick()
{
	if (ClickFn)
	{
		ClickFn();
	}
}

void UAstrosolCheatBind::HandleCheck(bool bIsChecked)
{
	if (CheckFn)
	{
		CheckFn(bIsChecked);
	}
}

void UAstrosolCheatBind::HandleValue(float Value)
{
	if (ValueFn)
	{
		ValueFn(Value);
	}
}

void UAstrosolCheatBind::HandleCaptureBegin()
{
	if (CaptureBeginFn)
	{
		CaptureBeginFn();
	}
}

void UAstrosolCheatBind::HandleCaptureEnd()
{
	if (CaptureEndFn)
	{
		CaptureEndFn();
	}
}

void UAstrosolCheatBind::HandleTextChanged(const FText& Text)
{
	if (TextChangedFn)
	{
		TextChangedFn(Text);
	}
}

void UAstrosolCheatBind::HandleTextCommit(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType != ETextCommit::OnEnter && CommitType != ETextCommit::OnUserMovedFocus)
	{
		return;
	}
	if (TextCommitFn)
	{
		TextCommitFn(Text, CommitType);
	}
}

UAstrosolCheatButton::UAstrosolCheatButton(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(false);
}

UAstrosolCheatCheckBox::UAstrosolCheatCheckBox(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	InitIsFocusable(false);
}

void UAstrosolCheatWidget::SetOwnerCharacter(AAstrosolCharacter* InCharacter)
{
	OwnerCharacter = InCharacter;
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(false);
	BuildCheatMenu();
}

void UAstrosolCheatWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetIsFocusable(false);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	SetRenderOpacity(1.0f);
	BuildCheatMenu();
	RefreshCheatMenu();
}

UAstrosolCheatBind* UAstrosolCheatWidget::MakeBind()
{
	UAstrosolCheatBind* Bind = NewObject<UAstrosolCheatBind>(this);
	if (!Bind)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat bind"),
			TEXT("UAstrosolCheatWidget::MakeBind"),
			TEXT("Failed to create a cheat menu binder"));
		return nullptr;
	}
	ActionBinds.Add(Bind);
	return Bind;
}

void UAstrosolCheatWidget::BindClick(UButton* Button, TFunction<void()> Fn)
{
	if (!Button)
	{
		return;
	}
	if (UAstrosolCheatBind* Bind = MakeBind())
	{
		Bind->ClickFn = MoveTemp(Fn);
		Button->OnClicked.AddDynamic(Bind, &UAstrosolCheatBind::HandleClick);
	}
}

void UAstrosolCheatWidget::BindCheck(UCheckBox* Check, TFunction<void(bool)> Fn)
{
	if (!Check)
	{
		return;
	}
	if (UAstrosolCheatBind* Bind = MakeBind())
	{
		Bind->CheckFn = MoveTemp(Fn);
		Check->OnCheckStateChanged.AddDynamic(Bind, &UAstrosolCheatBind::HandleCheck);
	}
}

void UAstrosolCheatWidget::BindSlider(
	USlider* Slider,
	TFunction<void(float)> ValueFn,
	TFunction<void()> BeginFn,
	TFunction<void()> EndFn)
{
	if (!Slider)
	{
		return;
	}
	if (UAstrosolCheatBind* Bind = MakeBind())
	{
		Bind->ValueFn = MoveTemp(ValueFn);
		Bind->CaptureBeginFn = MoveTemp(BeginFn);
		Bind->CaptureEndFn = MoveTemp(EndFn);
		Slider->OnValueChanged.AddDynamic(Bind, &UAstrosolCheatBind::HandleValue);
		Slider->OnMouseCaptureBegin.AddDynamic(Bind, &UAstrosolCheatBind::HandleCaptureBegin);
		Slider->OnMouseCaptureEnd.AddDynamic(Bind, &UAstrosolCheatBind::HandleCaptureEnd);
	}
}

void UAstrosolCheatWidget::BindText(
	UEditableTextBox* Field,
	TFunction<void(const FText&)> ChangedFn,
	TFunction<void(const FText&, ETextCommit::Type)> CommitFn)
{
	if (!Field)
	{
		return;
	}
	if (UAstrosolCheatBind* Bind = MakeBind())
	{
		Bind->TextChangedFn = MoveTemp(ChangedFn);
		Bind->TextCommitFn = MoveTemp(CommitFn);
		if (Bind->TextChangedFn)
		{
			Field->OnTextChanged.AddDynamic(Bind, &UAstrosolCheatBind::HandleTextChanged);
		}
		if (Bind->TextCommitFn)
		{
			Field->OnTextCommitted.AddDynamic(Bind, &UAstrosolCheatBind::HandleTextCommit);
		}
	}
}

UTextBlock* UAstrosolCheatWidget::MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size)
{
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Label)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat label"),
			TEXT("UAstrosolCheatWidget::MakeLabel"),
			TEXT("Failed to create a cheat menu label"));
		return nullptr;
	}
	Label->SetText(FText::FromString(Text));
	Label->SetColorAndOpacity(FSlateColor(Color));
	Label->SetFont(AstrosolUi::Font(Size));
	return Label;
}

UButton* UAstrosolCheatWidget::MakeTextButton(const FName& Name, const FString& Label, TObjectPtr<UTextBlock>* OutLabel)
{
	UButton* Button = WidgetTree->ConstructWidget<UAstrosolCheatButton>(UAstrosolCheatButton::StaticClass(), Name);
	UTextBlock* Text = MakeLabel(Label, AstrosolCheatUi::Text, 12);
	if (!Button || !Text)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat button"),
			TEXT("UAstrosolCheatWidget::MakeTextButton"),
			TEXT("Failed to create a cheat menu button"));
		return nullptr;
	}
	const FAstrosolUiTheme& T = AstrosolUi::Theme();
	FButtonStyle Style = Button->GetStyle();
	Style.SetNormal(AstrosolUi::Box(T.Raised, T.Line, 1.0f));
	Style.SetHovered(AstrosolUi::Box(AstrosolUi::Mix(T.Raised, T.Accent, 0.15f), T.Accent, 1.0f));
	Style.SetPressed(AstrosolUi::Box(T.Slot, T.Accent, 1.0f));
	Style.SetDisabled(AstrosolUi::Box(T.Slot, T.Line, 1.0f));
	Style.SetNormalPadding(FMargin(8.0f, 3.0f));
	Style.SetPressedPadding(FMargin(8.0f, 3.0f));
	Button->SetStyle(Style);
	Button->SetContent(Text);
	if (OutLabel)
	{
		*OutLabel = Text;
	}
	return Button;
}

UCheckBox* UAstrosolCheatWidget::MakePauseCheck(const FName& Name)
{
	UCheckBox* Check = WidgetTree->ConstructWidget<UAstrosolCheatCheckBox>(UAstrosolCheatCheckBox::StaticClass(), Name);
	if (!Check)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat pause"),
			TEXT("UAstrosolCheatWidget::MakePauseCheck"),
			TEXT("Failed to create a pause checkbox"));
		return nullptr;
	}
	const FAstrosolUiTheme& T = AstrosolUi::Theme();
	FCheckBoxStyle Style = Check->GetWidgetStyle();
	FSlateBrush Off = AstrosolUi::Box(T.Slot, T.Muted, 1.0f);
	FSlateBrush OffOver = AstrosolUi::Box(T.Slot, T.Accent, 1.0f);
	FSlateBrush On = AstrosolUi::Box(T.Accent, T.Accent, 1.0f);
	Off.ImageSize = OffOver.ImageSize = On.ImageSize = FVector2D(16.0f, 16.0f);
	Style.SetUncheckedImage(Off).SetUncheckedHoveredImage(OffOver).SetUncheckedPressedImage(OffOver);
	Style.SetCheckedImage(On).SetCheckedHoveredImage(On).SetCheckedPressedImage(On);
	Check->SetWidgetStyle(Style);
	return Check;
}

void UAstrosolCheatWidget::StyleField(UEditableTextBox* Field)
{
	if (!Field)
	{
		return;
	}

	AstrosolUi::StyleField(Field, 12.0f, AstrosolCheatUi::Gold);
}

UEditableTextBox* UAstrosolCheatWidget::MakeStatField(const FName& Name)
{
	UEditableTextBox* Field = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), Name);
	if (!Field)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat field"),
			TEXT("UAstrosolCheatWidget::MakeStatField"),
			TEXT("Failed to create a stat number field"));
		return nullptr;
	}
	Field->SetJustification(ETextJustify::Center);
	StyleField(Field);
	return Field;
}

void UAstrosolCheatWidget::StyleSlider(USlider* Slider)
{
	if (!Slider)
	{
		return;
	}
	Slider->IsFocusable = false;
	FSliderStyle Style = Slider->GetWidgetStyle();
	Style.NormalBarImage.TintColor = FSlateColor(AstrosolUi::Theme().Line);
	Style.HoveredBarImage.TintColor = FSlateColor(AstrosolUi::Theme().Muted);
	Style.NormalThumbImage.TintColor = FSlateColor(AstrosolCheatUi::Gold);
	Style.HoveredThumbImage.TintColor = FSlateColor(AstrosolCheatUi::Gold);
	Slider->SetWidgetStyle(Style);
}

USlider* UAstrosolCheatWidget::MakeSlider(const FName& Name, float MinValue, float MaxValue, float Step)
{
	USlider* Slider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(), Name);
	if (!Slider)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat slider"),
			TEXT("UAstrosolCheatWidget::MakeSlider"),
			TEXT("Failed to create a cheat menu slider"));
		return nullptr;
	}
	Slider->SetMinValue(MinValue);
	Slider->SetMaxValue(MaxValue);
	Slider->SetStepSize(Step);
	StyleSlider(Slider);
	return Slider;
}

UScrollBox* UAstrosolCheatWidget::MakeTabScroll(const FName& Name, UVerticalBox*& OutBox)
{
	UScrollBox* Scroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), Name);
	OutBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	if (!Scroll || !OutBox)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat tab scroll"),
			TEXT("UAstrosolCheatWidget::MakeTabScroll"),
			TEXT("Failed to create a cheat menu tab"));
		OutBox = nullptr;
		return nullptr;
	}
	AstrosolUi::StyleScroll(Scroll);
	Scroll->SetScrollBarVisibility(ESlateVisibility::Visible);
	Scroll->AddChild(OutBox);
	return Scroll;
}

void UAstrosolCheatWidget::AddSectionLabel(UVerticalBox* Box, const FString& Text)
{
	if (!Box)
	{
		return;
	}
	if (UTextBlock* Label = MakeLabel(Text, AstrosolCheatUi::Muted, 12))
	{
		if (UVerticalBoxSlot* ChildSlot = Box->AddChildToVerticalBox(Label))
		{
			ChildSlot->SetPadding(FMargin(0.0f, 8.0f, 0.0f, 4.0f));
		}
	}
}

UCheckBox* UAstrosolCheatWidget::AddCheckRow(UVerticalBox* Box, const FName& Name, const FString& Label)
{
	if (!Box)
	{
		return nullptr;
	}
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UCheckBox* Check = MakePauseCheck(Name);
	UTextBlock* Text = MakeLabel(Label, AstrosolCheatUi::Text, 13);
	if (!Row || !Check || !Text)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat check row"),
			TEXT("UAstrosolCheatWidget::AddCheckRow"),
			FString::Printf(TEXT("Failed to create the %s row"), *Label));
		return nullptr;
	}
	if (UHorizontalBoxSlot* CheckSlot = Row->AddChildToHorizontalBox(Check))
	{
		CheckSlot->SetVerticalAlignment(VAlign_Center);
		CheckSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
	}
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(Text))
	{
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(Row))
	{
		RowSlot->SetPadding(FMargin(0.0f, 2.0f));
	}
	return Check;
}

void UAstrosolCheatWidget::ApplyItemIcon(UImage* Icon, EAstrosolItemId Id, float IconSize)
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
		AstrosolLogFailure(
			TEXT("AstrosolCheat icon"),
			TEXT("UAstrosolCheatWidget::ApplyItemIcon"),
			FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(Id)));
		Icon->SetVisibility(ESlateVisibility::Hidden);
	}
}

void UAstrosolCheatWidget::BuildCheatMenu()
{
	if (bBuilt || !WidgetTree)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CheatRoot"));
	if (!Root)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat root"),
			TEXT("UAstrosolCheatWidget::BuildCheatMenu"),
			TEXT("Failed to create the cheat menu canvas"));
		return;
	}
	WidgetTree->RootWidget = Root;
	AstrosolCheatUi::LoadTheme();
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	USizeBox* PanelSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("CheatPanelSize"));
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("CheatPanel"));
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("CheatBox"));
	if (!PanelSize || !Panel || !Box)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat panel"),
			TEXT("UAstrosolCheatWidget::BuildCheatMenu"),
			TEXT("Failed to create the cheat menu panel"));
		return;
	}

	PanelSize->SetWidthOverride(AstrosolCheatUi::PanelWidth);
	PanelSize->SetHeightOverride(AstrosolCheatUi::PanelHeight);
	PanelSize->SetVisibility(ESlateVisibility::Visible);
	Panel->SetBrush(AstrosolUi::PanelBrush(0.97f));
	Panel->SetPadding(FMargin(12.0f, 10.0f));
	Panel->SetVisibility(ESlateVisibility::Visible);
	Panel->SetRenderOpacity(1.0f);
	Panel->SetContent(Box);
	PanelSize->SetContent(Panel);
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(PanelSize))
	{
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f));
		PanelSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		PanelSlot->SetPosition(FVector2D(AstrosolCheatUi::PanelLeft, AstrosolCheatUi::PanelTop));
		PanelSlot->SetSize(FVector2D(AstrosolCheatUi::PanelWidth, AstrosolCheatUi::PanelHeight));
		PanelSlot->SetAutoSize(false);
		PanelSlot->SetZOrder(1);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat panel slot"),
			TEXT("UAstrosolCheatWidget::BuildCheatMenu"),
			TEXT("Failed to place the cheat menu panel on the canvas"));
		return;
	}

	if (UTextBlock* Title = MakeLabel(TEXT("DEV"), AstrosolCheatUi::Gold, 16))
	{
		Title->SetJustification(ETextJustify::Center);
		if (UVerticalBoxSlot* TitleSlot = Box->AddChildToVerticalBox(Title))
		{
			TitleSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
		}
	}

	UHorizontalBox* TabRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CheatTabs"));
	TabLabels.Reset();
	if (TabRow)
	{
		for (int32 Index = 0; Index < AstrosolCheatUi::TabCount; ++Index)
		{
			TObjectPtr<UTextBlock> TabLabel;
			UButton* TabButton = MakeTextButton(
				*FString::Printf(TEXT("CheatTab_%d"), Index),
				AstrosolCheatUi::TabName(Index),
				&TabLabel);
			if (!TabButton)
			{
				continue;
			}
			const int32 TabIndex = Index;
			BindClick(TabButton, [this, TabIndex]() { ShowTab(TabIndex); });
			if (UHorizontalBoxSlot* TabSlot = TabRow->AddChildToHorizontalBox(TabButton))
			{
				TabSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
			TabLabels.Add(TabLabel);
		}
		if (UVerticalBoxSlot* TabRowSlot = Box->AddChildToVerticalBox(TabRow))
		{
			TabRowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
	}

	TabSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("CheatTabSwitcher"));
	if (!TabSwitcher)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat tabs"),
			TEXT("UAstrosolCheatWidget::BuildCheatMenu"),
			TEXT("Failed to create the cheat menu tab switcher"));
		return;
	}

	UVerticalBox* StatsBox = nullptr;
	UVerticalBox* PlayerBox = nullptr;
	UVerticalBox* WorldBox = nullptr;
	UVerticalBox* DebugBox = nullptr;
	UScrollBox* StatsScroll = MakeTabScroll(TEXT("CheatStatsScroll"), StatsBox);
	UScrollBox* PlayerScroll = MakeTabScroll(TEXT("CheatPlayerScroll"), PlayerBox);
	UScrollBox* WorldScroll = MakeTabScroll(TEXT("CheatWorldScroll"), WorldBox);
	UScrollBox* DebugScroll = MakeTabScroll(TEXT("CheatDebugScroll"), DebugBox);
	if (!StatsScroll || !PlayerScroll || !WorldScroll || !DebugScroll)
	{
		return;
	}

	BuildStatsTab(StatsBox);
	BuildPlayerTab(PlayerBox);
	BuildWorldTab(WorldBox);
	BuildDebugTab(DebugBox);

	TabSwitcher->AddChild(StatsScroll);
	TabSwitcher->AddChild(PlayerScroll);
	TabSwitcher->AddChild(WorldScroll);
	TabSwitcher->AddChild(DebugScroll);
	if (UVerticalBoxSlot* SwitchSlot = Box->AddChildToVerticalBox(TabSwitcher))
	{
		SwitchSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		SwitchSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
	}

	StatusLabel = MakeLabel(TEXT(""), AstrosolCheatUi::Muted, 12);
	if (StatusLabel)
	{
		StatusLabel->SetAutoWrapText(true);
		if (UVerticalBoxSlot* StatusSlot = Box->AddChildToVerticalBox(StatusLabel))
		{
			StatusSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
		}
	}

	bBuilt = true;
	ShowTab(AstrosolCheatUi::LastTab);
}

void UAstrosolCheatWidget::BuildStatsTab(UVerticalBox* Box)
{
	if (!Box)
	{
		return;
	}

	UHorizontalBox* InstantRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("InstantRow"));
	InstantCraftCheck = MakePauseCheck(TEXT("InstantCraft"));
	UTextBlock* InstantLabel = MakeLabel(TEXT("Instant craft"), AstrosolCheatUi::Text, 13);
	if (InstantRow && InstantCraftCheck && InstantLabel)
	{
		InstantCraftCheck->OnCheckStateChanged.AddDynamic(this, &UAstrosolCheatWidget::HandleInstantCraftChanged);
		if (UHorizontalBoxSlot* CheckSlot = InstantRow->AddChildToHorizontalBox(InstantCraftCheck))
		{
			CheckSlot->SetVerticalAlignment(VAlign_Center);
			CheckSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* LabelSlot = InstantRow->AddChildToHorizontalBox(InstantLabel))
		{
			LabelSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(InstantRow))
		{
			RowSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
	}

	UHorizontalBox* AllRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("AllRow"));
	UButton* PauseAllButton = MakeTextButton(TEXT("PauseAll"), TEXT("Pause all"), &PauseAllLabel);
	UButton* RefillAllButton = MakeTextButton(TEXT("RefillAll"), TEXT("Refill all"));
	UButton* EmptyAllButton = MakeTextButton(TEXT("EmptyAll"), TEXT("Empty all"));
	if (AllRow && PauseAllButton && RefillAllButton && EmptyAllButton)
	{
		PauseAllButton->OnClicked.AddDynamic(this, &UAstrosolCheatWidget::HandlePauseAll);
		RefillAllButton->OnClicked.AddDynamic(this, &UAstrosolCheatWidget::HandleRefillAll);
		EmptyAllButton->OnClicked.AddDynamic(this, &UAstrosolCheatWidget::HandleEmptyAll);
		AllRow->AddChildToHorizontalBox(PauseAllButton);
		if (UHorizontalBoxSlot* RefillSlot = AllRow->AddChildToHorizontalBox(RefillAllButton))
		{
			RefillSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* EmptySlot = AllRow->AddChildToHorizontalBox(EmptyAllButton))
		{
			EmptySlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
		}
		if (UVerticalBoxSlot* AllSlot = Box->AddChildToVerticalBox(AllRow))
		{
			AllSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
		}
	}

	if (UTextBlock* StatsTitle = MakeLabel(TEXT("Stats"), AstrosolCheatUi::Muted, 12))
	{
		if (UVerticalBoxSlot* StatsSlot = Box->AddChildToVerticalBox(StatsTitle))
		{
			StatsSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		}
	}

	StatFields.Reset();
	StatPauses.Reset();
	StatBinders.Reset();

	for (int32 Index = 0; Index < AstrosolDevFlags::StatCount; ++Index)
	{
		const EAstrosolDevStat Stat = StatFromIndex(Index);
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		UTextBlock* Name = MakeLabel(AstrosolDevFlags::StatLabel(Stat), AstrosolCheatUi::Text, 13);
		USizeBox* NameSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UEditableTextBox* Field = MakeStatField(*FString::Printf(TEXT("DevStat_%s"), AstrosolDevFlags::StatKey(Stat)));
		USizeBox* FieldSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UCheckBox* Pause = MakePauseCheck(*FString::Printf(TEXT("DevPause_%s"), AstrosolDevFlags::StatKey(Stat)));
		UTextBlock* PauseLabel = MakeLabel(TEXT("Pause"), AstrosolCheatUi::Text, 12);
		UButton* Refill = MakeTextButton(*FString::Printf(TEXT("DevRefill_%s"), AstrosolDevFlags::StatKey(Stat)), TEXT("Refill"));
		USizeBox* RefillSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UAstrosolCheatStatBinder* Binder = NewObject<UAstrosolCheatStatBinder>(this);
		if (!Row || !Name || !NameSize || !Field || !FieldSize || !Pause || !PauseLabel || !Refill || !RefillSize || !Binder)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCheat row"),
				TEXT("UAstrosolCheatWidget::BuildStatsTab"),
				FString::Printf(TEXT("Failed to create the %s row"), AstrosolDevFlags::StatLabel(Stat)));
			continue;
		}

		Binder->StatIndex = Index;
		Binder->OwnerWidget = this;
		NameSize->SetWidthOverride(AstrosolCheatUi::LabelWidth);
		NameSize->SetContent(Name);
		FieldSize->SetWidthOverride(AstrosolCheatUi::FieldWidth);
		FieldSize->SetContent(Field);
		RefillSize->SetWidthOverride(AstrosolCheatUi::ButtonWidth);
		RefillSize->SetContent(Refill);

		Field->OnTextCommitted.AddDynamic(Binder, &UAstrosolCheatStatBinder::HandleTextCommitted);
		Pause->OnCheckStateChanged.AddDynamic(Binder, &UAstrosolCheatStatBinder::HandlePauseChanged);
		Refill->OnClicked.AddDynamic(Binder, &UAstrosolCheatStatBinder::HandleRefill);

		if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameSize))
		{
			NameSlot->SetVerticalAlignment(VAlign_Center);
			NameSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* FieldSlot = Row->AddChildToHorizontalBox(FieldSize))
		{
			FieldSlot->SetVerticalAlignment(VAlign_Center);
			FieldSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* PauseSlot = Row->AddChildToHorizontalBox(Pause))
		{
			PauseSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UHorizontalBoxSlot* PauseLabelSlot = Row->AddChildToHorizontalBox(PauseLabel))
		{
			PauseLabelSlot->SetVerticalAlignment(VAlign_Center);
			PauseLabelSlot->SetPadding(FMargin(4.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* RefillSlot = Row->AddChildToHorizontalBox(RefillSize))
		{
			RefillSlot->SetVerticalAlignment(VAlign_Center);
			RefillSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
		}

		if (AstrosolDevFlags::StatHasEmpty(Stat))
		{
			UButton* Empty = MakeTextButton(*FString::Printf(TEXT("DevEmpty_%s"), AstrosolDevFlags::StatKey(Stat)), TEXT("Empty"));
			USizeBox* EmptySize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			if (Empty && EmptySize)
			{
				Empty->OnClicked.AddDynamic(Binder, &UAstrosolCheatStatBinder::HandleEmpty);
				EmptySize->SetWidthOverride(AstrosolCheatUi::ButtonWidth);
				EmptySize->SetContent(Empty);
				if (UHorizontalBoxSlot* EmptySlot = Row->AddChildToHorizontalBox(EmptySize))
				{
					EmptySlot->SetVerticalAlignment(VAlign_Center);
				}
			}
		}
		else
		{
			USizeBox* EmptyPad = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			if (EmptyPad)
			{
				EmptyPad->SetWidthOverride(AstrosolCheatUi::ButtonWidth);
				Row->AddChildToHorizontalBox(EmptyPad);
			}
		}

		if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(Row))
		{
			RowSlot->SetPadding(FMargin(0.0f, 2.0f));
		}

		StatFields.Add(Field);
		StatPauses.Add(Pause);
		StatBinders.Add(Binder);
	}
}

void UAstrosolCheatWidget::BuildPlayerTab(UVerticalBox* Box)
{
	if (!Box)
	{
		return;
	}

	AddSectionLabel(Box, TEXT("Move"));
	FlyCheck = AddCheckRow(Box, TEXT("DevFly"), TEXT("Fly"));
	NoclipCheck = AddCheckRow(Box, TEXT("DevNoclip"), TEXT("Noclip"));
	BindCheck(FlyCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetFlying(bOn);
			RefreshCheatMenu();
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolCheat fly"),
				TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
				TEXT("Dev tools are missing"));
		}
	});
	BindCheck(NoclipCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetNoclip(bOn);
			RefreshCheatMenu();
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolCheat noclip"),
				TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
				TEXT("Dev tools are missing"));
		}
	});

	UHorizontalBox* SpeedRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("FlySpeedRow"));
	UTextBlock* SpeedName = MakeLabel(TEXT("Fly speed"), AstrosolCheatUi::Text, 13);
	FlySpeedSlider = MakeSlider(TEXT("FlySpeed"), 2.0f, 100.0f, 0.5f);
	FlySpeedLabel = MakeLabel(TEXT("8 m/s"), AstrosolCheatUi::Text, 12);
	if (SpeedRow && SpeedName && FlySpeedSlider && FlySpeedLabel)
	{
		BindSlider(
			FlySpeedSlider,
			[this](float Value)
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SetFlySpeed(Value);
				}
				if (FlySpeedLabel)
				{
					FlySpeedLabel->SetText(FText::FromString(FString::Printf(TEXT("%.1f m/s"), Value)));
				}
			},
			[this]() { bFlySliderHeld = true; },
			[this]()
			{
				bFlySliderHeld = false;
				RefreshCheatMenu();
			});
		if (UHorizontalBoxSlot* NameSlot = SpeedRow->AddChildToHorizontalBox(SpeedName))
		{
			NameSlot->SetVerticalAlignment(VAlign_Center);
			NameSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* SliderSlot = SpeedRow->AddChildToHorizontalBox(FlySpeedSlider))
		{
			SliderSlot->SetVerticalAlignment(VAlign_Center);
			SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			SliderSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* ValueSlot = SpeedRow->AddChildToHorizontalBox(FlySpeedLabel))
		{
			ValueSlot->SetVerticalAlignment(VAlign_Center);
		}
		if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(SpeedRow))
		{
			RowSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 4.0f));
		}
	}

	AddSectionLabel(Box, TEXT("Tools"));
	InstantMineCheck = AddCheckRow(Box, TEXT("DevInstantMine"), TEXT("Instant mine"));
	UnlimitedJetCheck = AddCheckRow(Box, TEXT("DevUnlimitedJet"), TEXT("Unlimited jet"));
	BindCheck(InstantMineCheck, [](bool bOn) { AstrosolDevFlags::SetInstantMine(bOn); });
	BindCheck(UnlimitedJetCheck, [](bool bOn) { AstrosolDevFlags::SetUnlimitedJet(bOn); });

	AddSectionLabel(Box, TEXT("Crafter"));
	UHorizontalBox* CrafterRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("CrafterRow"));
	CrafterLabels.Reset();
	if (CrafterRow)
	{
		for (int32 Tier = 0; Tier < 5; ++Tier)
		{
			TObjectPtr<UTextBlock> Label;
			UButton* Button = MakeTextButton(
				*FString::Printf(TEXT("Crafter_%d"), Tier),
				AstrosolCheatUi::CrafterName(Tier),
				&Label);
			if (!Button)
			{
				continue;
			}
			BindClick(Button, [this, Tier]()
			{
				AstrosolDevFlags::SetCrafterTier(Tier);
				RefreshCheatMenu();
			});
			if (UHorizontalBoxSlot* ChildSlot = CrafterRow->AddChildToHorizontalBox(Button))
			{
				ChildSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
			CrafterLabels.Add(Label);
		}
		Box->AddChildToVerticalBox(CrafterRow);
	}

	AddSectionLabel(Box, TEXT("Give items"));
	ItemSearchField = MakeStatField(TEXT("ItemSearch"));
	if (ItemSearchField)
	{
		ItemSearchField->SetJustification(ETextJustify::Left);
		ItemSearchField->SetHintText(FText::FromString(TEXT("Search items")));
		BindText(
			ItemSearchField,
			[this](const FText&) { FilterItemList(); },
			[this](const FText&, ETextCommit::Type) { FilterItemList(); });
		if (UVerticalBoxSlot* SearchSlot = Box->AddChildToVerticalBox(ItemSearchField))
		{
			SearchSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		}
	}

	USizeBox* ListSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ItemListSize"));
	ItemListBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ItemList"));
	AstrosolUi::StyleScroll(ItemListBox);
	ItemListInner = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ItemListInner"));
	if (ListSize && ItemListBox && ItemListInner)
	{
		ListSize->SetHeightOverride(AstrosolCheatUi::ItemListHeight);
		ItemListBox->SetScrollBarVisibility(ESlateVisibility::Visible);
		ItemListBox->AddChild(ItemListInner);
		ListSize->SetContent(ItemListBox);
		if (UVerticalBoxSlot* ListSlot = Box->AddChildToVerticalBox(ListSize))
		{
			ListSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		}
	}

	SelectedItemLabel = MakeLabel(TEXT("No item selected"), AstrosolCheatUi::Muted, 12);
	if (SelectedItemLabel)
	{
		Box->AddChildToVerticalBox(SelectedItemLabel);
	}

	UHorizontalBox* AmountRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GiveAmountRow"));
	UTextBlock* AmountName = MakeLabel(TEXT("Amount"), AstrosolCheatUi::Text, 13);
	GiveAmountField = MakeStatField(TEXT("GiveAmount"));
	USizeBox* AmountSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	if (AmountRow && AmountName && GiveAmountField && AmountSize)
	{
		GiveAmountField->SetText(FText::FromString(TEXT("10")));
		BindText(
			GiveAmountField,
			nullptr,
			[this](const FText& Text, ETextCommit::Type) { ApplyGiveAmountText(Text.ToString()); });
		AmountSize->SetWidthOverride(72.0f);
		AmountSize->SetContent(GiveAmountField);
		if (UHorizontalBoxSlot* NameSlot = AmountRow->AddChildToHorizontalBox(AmountName))
		{
			NameSlot->SetVerticalAlignment(VAlign_Center);
			NameSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* FieldSlot = AmountRow->AddChildToHorizontalBox(AmountSize))
		{
			FieldSlot->SetVerticalAlignment(VAlign_Center);
			FieldSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		for (int32 Amount : AstrosolCheatUi::QuickAmounts)
		{
			UButton* Quick = MakeTextButton(*FString::Printf(TEXT("GiveQuick_%d"), Amount), FString::FromInt(Amount));
			if (!Quick)
			{
				continue;
			}
			BindClick(Quick, [this, Amount]()
			{
				GiveAmount = Amount;
				if (GiveAmountField)
				{
					GiveAmountField->SetText(FText::FromString(FString::FromInt(Amount)));
				}
			});
			if (UHorizontalBoxSlot* QuickSlot = AmountRow->AddChildToHorizontalBox(Quick))
			{
				QuickSlot->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
				QuickSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		UButton* GiveButton = MakeTextButton(TEXT("GiveItem"), TEXT("Give"));
		if (GiveButton)
		{
			BindClick(GiveButton, [this]()
			{
				if (GiveAmountField)
				{
					ApplyGiveAmountText(GiveAmountField->GetText().ToString());
				}
				UAstrosolInventoryComponent* Pack = Inventory();
				if (!Pack)
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat give"),
						TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
						TEXT("Inventory is missing"));
					return;
				}
				if (SelectedItemId == EAstrosolItemId::None)
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat give"),
						TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
						TEXT("No item is selected"));
					return;
				}
				if (!Pack->AddItem(SelectedItemId, GiveAmount))
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat give"),
						TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
						FString::Printf(
							TEXT("Could not give %d of %s"),
							GiveAmount,
							AstrosolItems::DisplayName(SelectedItemId)));
				}
			});
			if (UHorizontalBoxSlot* GiveSlot = AmountRow->AddChildToHorizontalBox(GiveButton))
			{
				GiveSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
				GiveSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		if (UVerticalBoxSlot* AmountSlot = Box->AddChildToVerticalBox(AmountRow))
		{
			AmountSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 8.0f));
		}
	}

	UButton* ClearButton = MakeTextButton(TEXT("ClearBackpack"), TEXT("Clear backpack"), &ClearBackpackLabel);
	if (ClearButton)
	{
		BindClick(ClearButton, [this]()
		{
			if (!bClearArmed)
			{
				bClearArmed = true;
				SyncClearBackpackLabel();
				return;
			}
			bClearArmed = false;
			SyncClearBackpackLabel();
			if (UAstrosolInventoryComponent* Pack = Inventory())
			{
				Pack->ClearBackpack();
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolCheat clear backpack"),
					TEXT("UAstrosolCheatWidget::BuildPlayerTab"),
					TEXT("Inventory is missing"));
			}
		});
		Box->AddChildToVerticalBox(ClearButton);
	}
}

void UAstrosolCheatWidget::BuildWorldTab(UVerticalBox* Box)
{
	if (!Box)
	{
		return;
	}

	AddSectionLabel(Box, TEXT("Time of day"));
	UHorizontalBox* ClockRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ClockRow"));
	ClockLabel = MakeLabel(TEXT("14:00"), AstrosolCheatUi::Gold, 14);
	TimeSlider = MakeSlider(TEXT("TimeOfDay"), 0.0f, 24.0f, 0.05f);
	if (ClockRow && ClockLabel && TimeSlider)
	{
		BindSlider(
			TimeSlider,
			[this](float Value)
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SetClockHours(Value);
					if (ClockLabel)
					{
						ClockLabel->SetText(FText::FromString(Tools->GetClockText()));
					}
				}
			},
			[this]() { bTimeSliderHeld = true; },
			[this]()
			{
				bTimeSliderHeld = false;
				RefreshCheatMenu();
			});
		if (UHorizontalBoxSlot* ClockSlot = ClockRow->AddChildToHorizontalBox(ClockLabel))
		{
			ClockSlot->SetVerticalAlignment(VAlign_Center);
			ClockSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* SliderSlot = ClockRow->AddChildToHorizontalBox(TimeSlider))
		{
			SliderSlot->SetVerticalAlignment(VAlign_Center);
			SliderSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
		Box->AddChildToVerticalBox(ClockRow);
	}

	UHorizontalBox* TimeButtons = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TimeButtons"));
	if (TimeButtons)
	{
		const TCHAR* Names[] = { TEXT("Dawn"), TEXT("Noon"), TEXT("Dusk"), TEXT("Midnight") };
		const float Hours[] = { 6.0f, 12.0f, 18.0f, 0.0f };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			UButton* Button = MakeTextButton(*FString::Printf(TEXT("Time_%d"), Index), Names[Index]);
			if (!Button)
			{
				continue;
			}
			const float Hour = Hours[Index];
			BindClick(Button, [this, Hour]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SetClockHours(Hour);
					RefreshCheatMenu();
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat time"),
						TEXT("UAstrosolCheatWidget::BuildWorldTab"),
						TEXT("Dev tools are missing"));
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = TimeButtons->AddChildToHorizontalBox(Button))
			{
				ChildSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
		}
		if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(TimeButtons))
		{
			RowSlot->SetPadding(FMargin(0.0f, 4.0f, 0.0f, 4.0f));
		}
	}

	AddSectionLabel(Box, TEXT("Sky speed"));
	UHorizontalBox* SkyRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SkySpeedRow"));
	SkySpeedLabels.Reset();
	if (SkyRow)
	{
		for (int32 Index = 0; Index < 4; ++Index)
		{
			TObjectPtr<UTextBlock> Label;
			UButton* Button = MakeTextButton(
				*FString::Printf(TEXT("SkySpeed_%d"), Index),
				AstrosolCheatUi::SkySpeedNames[Index],
				&Label);
			if (!Button)
			{
				continue;
			}
			const float Speed = AstrosolCheatUi::SkySpeeds[Index];
			BindClick(Button, [this, Speed]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SetSkySpeed(Speed);
					RefreshCheatMenu();
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat sky speed"),
						TEXT("UAstrosolCheatWidget::BuildWorldTab"),
						TEXT("Dev tools are missing"));
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = SkyRow->AddChildToHorizontalBox(Button))
			{
				ChildSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
			SkySpeedLabels.Add(Label);
		}
		Box->AddChildToVerticalBox(SkyRow);
	}

	AddSectionLabel(Box, TEXT("Teleport (meters)"));
	UHorizontalBox* TeleportRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TeleportRow"));
	TeleportXField = MakeStatField(TEXT("TeleportX"));
	TeleportYField = MakeStatField(TEXT("TeleportY"));
	TeleportZField = MakeStatField(TEXT("TeleportZ"));
	if (TeleportRow && TeleportXField && TeleportYField && TeleportZField)
	{
		UEditableTextBox* Fields[] = { TeleportXField, TeleportYField, TeleportZField };
		const TCHAR* Axis[] = { TEXT("X"), TEXT("Y"), TEXT("Z") };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			UTextBlock* AxisLabel = MakeLabel(Axis[Index], AstrosolCheatUi::Muted, 12);
			USizeBox* FieldSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			if (!AxisLabel || !FieldSize)
			{
				continue;
			}
			UEditableTextBox* Field = Fields[Index];
			BindText(
				Field,
				[this](const FText&) { bTeleportEdited = true; },
				[this, Field](const FText&, ETextCommit::Type) { ApplyTeleportField(Field); });
			FieldSize->SetWidthOverride(88.0f);
			FieldSize->SetContent(Field);
			if (UHorizontalBoxSlot* AxisSlot = TeleportRow->AddChildToHorizontalBox(AxisLabel))
			{
				AxisSlot->SetVerticalAlignment(VAlign_Center);
				AxisSlot->SetPadding(FMargin(Index == 0 ? 0.0f : 8.0f, 0.0f, 4.0f, 0.0f));
			}
			if (UHorizontalBoxSlot* FieldSlot = TeleportRow->AddChildToHorizontalBox(FieldSize))
			{
				FieldSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		UButton* FillButton = MakeTextButton(TEXT("FillPosition"), TEXT("Fill current"));
		if (FillButton)
		{
			BindClick(FillButton, [this]() { FillTeleportFromPlayer(); });
			if (UHorizontalBoxSlot* FillSlot = TeleportRow->AddChildToHorizontalBox(FillButton))
			{
				FillSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
				FillSlot->SetVerticalAlignment(VAlign_Center);
			}
		}
		Box->AddChildToVerticalBox(TeleportRow);
	}

	UHorizontalBox* GoRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("TeleportGoRow"));
	if (GoRow)
	{
		UButton* GoButton = MakeTextButton(TEXT("TeleportGo"), TEXT("Teleport"));
		UButton* PodButton = MakeTextButton(TEXT("TeleportPod"), TEXT("Drop pod"));
		UButton* SurfaceButton = MakeTextButton(TEXT("TeleportSurface"), TEXT("Surface"));
		UButton* SaveButton = MakeTextButton(TEXT("SaveSpot"), TEXT("Save spot"));
		UButton* ReturnButton = MakeTextButton(TEXT("ReturnSpot"), TEXT("Return to spot"));
		if (GoButton)
		{
			BindClick(GoButton, [this]()
			{
				UAstrosolDevToolsComponent* Tools = DevTools();
				if (!Tools || !TeleportXField || !TeleportYField || !TeleportZField)
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat teleport"),
						TEXT("UAstrosolCheatWidget::BuildWorldTab"),
						TEXT("Dev tools or teleport fields are missing"));
					return;
				}
				float X = 0.0f;
				float Y = 0.0f;
				float Z = 0.0f;
				if (!ParseFloatText(TeleportXField->GetText().ToString(), X)
					|| !ParseFloatText(TeleportYField->GetText().ToString(), Y)
					|| !ParseFloatText(TeleportZField->GetText().ToString(), Z))
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat teleport"),
						TEXT("UAstrosolCheatWidget::BuildWorldTab"),
						TEXT("Teleport fields are not numbers"));
					RefreshCheatMenu();
					return;
				}
				Tools->TeleportTo(FVector(X, Y, Z));
				bTeleportEdited = false;
				RefreshCheatMenu();
			});
			GoRow->AddChildToHorizontalBox(GoButton);
		}
		if (PodButton)
		{
			BindClick(PodButton, [this]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->TeleportToDropPod();
					bTeleportEdited = false;
					RefreshCheatMenu();
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = GoRow->AddChildToHorizontalBox(PodButton))
			{
				ChildSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		if (SurfaceButton)
		{
			BindClick(SurfaceButton, [this]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->TeleportToSurface();
					bTeleportEdited = false;
					RefreshCheatMenu();
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = GoRow->AddChildToHorizontalBox(SurfaceButton))
			{
				ChildSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		if (SaveButton)
		{
			BindClick(SaveButton, [this]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SaveSpot();
					RefreshCheatMenu();
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = GoRow->AddChildToHorizontalBox(SaveButton))
			{
				ChildSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		if (ReturnButton)
		{
			BindClick(ReturnButton, [this]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->ReturnToSavedSpot();
					bTeleportEdited = false;
					RefreshCheatMenu();
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = GoRow->AddChildToHorizontalBox(ReturnButton))
			{
				ChildSlot->SetPadding(FMargin(6.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		if (UVerticalBoxSlot* RowSlot = Box->AddChildToVerticalBox(GoRow))
		{
			RowSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 4.0f));
		}
	}

	AddSectionLabel(Box, TEXT("World seed"));
	UHorizontalBox* SeedRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("SeedRow"));
	SeedLabel = MakeLabel(TEXT("0"), AstrosolCheatUi::Text, 13);
	UButton* CopyButton = MakeTextButton(TEXT("CopySeed"), TEXT("Copy"));
	if (SeedRow && SeedLabel && CopyButton)
	{
		BindClick(CopyButton, [this]()
		{
			if (UAstrosolDevToolsComponent* Tools = DevTools())
			{
				Tools->CopyWorldSeed();
				RefreshCheatMenu();
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolCheat seed"),
					TEXT("UAstrosolCheatWidget::BuildWorldTab"),
					TEXT("Dev tools are missing"));
			}
		});
		if (UHorizontalBoxSlot* SeedSlot = SeedRow->AddChildToHorizontalBox(SeedLabel))
		{
			SeedSlot->SetVerticalAlignment(VAlign_Center);
			SeedSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
		}
		if (UHorizontalBoxSlot* CopySlot = SeedRow->AddChildToHorizontalBox(CopyButton))
		{
			CopySlot->SetVerticalAlignment(VAlign_Center);
		}
		Box->AddChildToVerticalBox(SeedRow);
	}
}

void UAstrosolCheatWidget::BuildDebugTab(UVerticalBox* Box)
{
	if (!Box)
	{
		return;
	}

	AddSectionLabel(Box, TEXT("View"));
	ChunkGridCheck = AddCheckRow(Box, TEXT("DevChunkGrid"), TEXT("Chunk borders"));
	InfoCheck = AddCheckRow(Box, TEXT("DevInfo"), TEXT("Info overlay"));
	HideHudCheck = AddCheckRow(Box, TEXT("DevHideHud"), TEXT("Hide HUD"));
	HideHelmetCheck = AddCheckRow(Box, TEXT("DevHideHelmet"), TEXT("Hide helmet"));
	BindCheck(ChunkGridCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetChunkGridShown(bOn);
		}
	});
	BindCheck(InfoCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetInfoShown(bOn);
		}
	});
	BindCheck(HideHudCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetHudHidden(bOn);
		}
	});
	BindCheck(HideHelmetCheck, [this](bool bOn)
	{
		if (UAstrosolDevToolsComponent* Tools = DevTools())
		{
			Tools->SetHelmetHidden(bOn);
		}
	});

	AddSectionLabel(Box, TEXT("Game speed"));
	UHorizontalBox* SpeedRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("GameSpeedRow"));
	GameSpeedLabels.Reset();
	if (SpeedRow)
	{
		for (int32 Index = 0; Index < 5; ++Index)
		{
			TObjectPtr<UTextBlock> Label;
			UButton* Button = MakeTextButton(
				*FString::Printf(TEXT("GameSpeed_%d"), Index),
				AstrosolCheatUi::GameSpeedNames[Index],
				&Label);
			if (!Button)
			{
				continue;
			}
			const float Speed = AstrosolCheatUi::GameSpeeds[Index];
			BindClick(Button, [this, Speed]()
			{
				if (UAstrosolDevToolsComponent* Tools = DevTools())
				{
					Tools->SetGameSpeed(Speed);
					RefreshCheatMenu();
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolCheat game speed"),
						TEXT("UAstrosolCheatWidget::BuildDebugTab"),
						TEXT("Dev tools are missing"));
				}
			});
			if (UHorizontalBoxSlot* ChildSlot = SpeedRow->AddChildToHorizontalBox(Button))
			{
				ChildSlot->SetPadding(FMargin(0.0f, 0.0f, 6.0f, 0.0f));
			}
			GameSpeedLabels.Add(Label);
		}
		Box->AddChildToVerticalBox(SpeedRow);
	}

	AddSectionLabel(Box, TEXT("Drop pod"));
	UButton* SkipDescent = MakeTextButton(TEXT("SkipDescent"), TEXT("Skip descent"));
	if (SkipDescent)
	{
		BindClick(SkipDescent, [this]()
		{
			AAstrosolCharacter* Character = OwnerCharacter.Get();
			AAstrosolDropPod* Pod = Character ? Character->GetDropPod() : nullptr;
			if (Pod)
			{
				Pod->SkipToLanded();
				RefreshCheatMenu();
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolCheat skip descent"),
					TEXT("UAstrosolCheatWidget::BuildDebugTab"),
					TEXT("The drop pod is missing"));
			}
		});
		Box->AddChildToVerticalBox(SkipDescent);
	}

	AddSectionLabel(Box, TEXT("Footprints"));
	UButton* ClearPrints = MakeTextButton(TEXT("ClearFootprints"), TEXT("Clear footprints"));
	if (ClearPrints)
	{
		BindClick(ClearPrints, [this]()
		{
			if (UAstrosolDevToolsComponent* Tools = DevTools())
			{
				Tools->ClearFootprints();
				RefreshCheatMenu();
			}
			else
			{
				AstrosolLogFailure(
					TEXT("AstrosolCheat footprints"),
					TEXT("UAstrosolCheatWidget::BuildDebugTab"),
					TEXT("Dev tools are missing"));
			}
		});
		Box->AddChildToVerticalBox(ClearPrints);
	}
}

void UAstrosolCheatWidget::ShowTab(int32 TabIndex)
{
	CommitFocusedStat();
	const int32 Clamped = FMath::Clamp(TabIndex, 0, AstrosolCheatUi::TabCount - 1);
	AstrosolCheatUi::LastTab = Clamped;
	if (TabSwitcher)
	{
		TabSwitcher->SetActiveWidgetIndex(Clamped);
	}
	if (Clamped != 1)
	{
		bClearArmed = false;
		SyncClearBackpackLabel();
	}
	SyncTabLabels();
}

void UAstrosolCheatWidget::SyncTabLabels()
{
	for (int32 Index = 0; Index < TabLabels.Num(); ++Index)
	{
		if (TabLabels[Index])
		{
			TabLabels[Index]->SetColorAndOpacity(FSlateColor(
				Index == AstrosolCheatUi::LastTab ? AstrosolCheatUi::Gold : AstrosolCheatUi::Text));
		}
	}
}

void UAstrosolCheatWidget::PopulateItemList()
{
	if (!ItemListInner || ItemIds.Num() > 0)
	{
		return;
	}

	AstrosolItems::GetAllItems(ItemIds);
	if (ItemIds.Num() == 0)
	{
		if (!bLoggedEmptyItems)
		{
			bLoggedEmptyItems = true;
			AstrosolLogFailure(
				TEXT("AstrosolCheat items"),
				TEXT("UAstrosolCheatWidget::PopulateItemList"),
				TEXT("GetAllItems returned no carryable pieces"));
		}
		return;
	}

	ItemRows.Reset();
	ItemRowBorders.Reset();
	for (const EAstrosolItemId Id : ItemIds)
	{
		UBorder* Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		UButton* Button = MakeTextButton(*FString::Printf(TEXT("GiveItem_%d"), static_cast<int32>(Id)), TEXT(""));
		UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
		USizeBox* IconSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
		UTextBlock* Name = MakeLabel(AstrosolItems::DisplayName(Id), AstrosolCheatUi::Text, 12);
		if (!Border || !Button || !Row || !IconSize || !Icon || !Name)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCheat item row"),
				TEXT("UAstrosolCheatWidget::PopulateItemList"),
				FString::Printf(TEXT("Failed to create a row for %s"), AstrosolItems::DisplayName(Id)));
			continue;
		}

		IconSize->SetWidthOverride(AstrosolCheatUi::ItemIcon);
		IconSize->SetHeightOverride(AstrosolCheatUi::ItemIcon);
		ApplyItemIcon(Icon, Id, AstrosolCheatUi::ItemIcon);
		IconSize->SetContent(Icon);
		if (UHorizontalBoxSlot* IconSlot = Row->AddChildToHorizontalBox(IconSize))
		{
			IconSlot->SetVerticalAlignment(VAlign_Center);
			IconSlot->SetPadding(FMargin(4.0f, 2.0f, 8.0f, 2.0f));
		}
		if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(Name))
		{
			NameSlot->SetVerticalAlignment(VAlign_Center);
		}

		FButtonStyle Style = Button->GetStyle();
		Style.Normal = AstrosolUi::Box(FLinearColor::Transparent);
		Style.Hovered = AstrosolUi::Box(FLinearColor(1.0f, 1.0f, 1.0f, 0.08f));
		Style.Pressed = AstrosolUi::Box(FLinearColor(1.0f, 1.0f, 1.0f, 0.12f));
		Button->SetStyle(Style);
		Button->SetContent(Row);
		BindClick(Button, [this, Id]() { SelectItem(Id); });

		Border->SetBrushColor(AstrosolCheatUi::Row);
		Border->SetPadding(FMargin(2.0f));
		Border->SetContent(Button);
		ItemListInner->AddChildToVerticalBox(Border);
		ItemRows.Add(Border);
		ItemRowBorders.Add(Border);
	}

	FilterItemList();
	SyncItemSelection();
}

void UAstrosolCheatWidget::FilterItemList()
{
	const FString Query = ItemSearchField ? ItemSearchField->GetText().ToString().TrimStartAndEnd() : FString();
	for (int32 Index = 0; Index < ItemRows.Num(); ++Index)
	{
		if (!ItemRows[Index] || !ItemIds.IsValidIndex(Index))
		{
			continue;
		}
		const FString Name = AstrosolItems::DisplayName(ItemIds[Index]);
		const FString Key = AstrosolItems::PieceKey(ItemIds[Index]).ToString();
		const bool bMatch = Query.IsEmpty()
			|| Name.Contains(Query, ESearchCase::IgnoreCase)
			|| Key.Contains(Query, ESearchCase::IgnoreCase);
		ItemRows[Index]->SetVisibility(bMatch ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UAstrosolCheatWidget::SelectItem(EAstrosolItemId Id)
{
	SelectedItemId = Id;
	SyncItemSelection();
}

void UAstrosolCheatWidget::SyncItemSelection()
{
	for (int32 Index = 0; Index < ItemRowBorders.Num(); ++Index)
	{
		if (ItemRowBorders[Index] && ItemIds.IsValidIndex(Index))
		{
			ItemRowBorders[Index]->SetBrushColor(
				ItemIds[Index] == SelectedItemId ? AstrosolCheatUi::RowSelected : AstrosolCheatUi::Row);
		}
	}
	if (SelectedItemLabel)
	{
		if (SelectedItemId == EAstrosolItemId::None)
		{
			SelectedItemLabel->SetText(FText::FromString(TEXT("No item selected")));
			SelectedItemLabel->SetColorAndOpacity(FSlateColor(AstrosolCheatUi::Muted));
		}
		else
		{
			SelectedItemLabel->SetText(FText::FromString(AstrosolItems::DisplayName(SelectedItemId)));
			SelectedItemLabel->SetColorAndOpacity(FSlateColor(AstrosolCheatUi::Text));
		}
	}
}

void UAstrosolCheatWidget::SyncChoiceLabels()
{
	const int32 Tier = AstrosolDevFlags::CrafterTier();
	for (int32 Index = 0; Index < CrafterLabels.Num(); ++Index)
	{
		if (CrafterLabels[Index])
		{
			CrafterLabels[Index]->SetColorAndOpacity(FSlateColor(
				Index == Tier ? AstrosolCheatUi::Gold : AstrosolCheatUi::Text));
		}
	}

	if (UAstrosolDevToolsComponent* Tools = DevTools())
	{
		const float Sky = Tools->GetSkySpeed();
		for (int32 Index = 0; Index < SkySpeedLabels.Num(); ++Index)
		{
			if (SkySpeedLabels[Index])
			{
				const bool bMatch = FMath::IsNearlyEqual(Sky, AstrosolCheatUi::SkySpeeds[Index], 0.01f);
				SkySpeedLabels[Index]->SetColorAndOpacity(FSlateColor(
					bMatch ? AstrosolCheatUi::Gold : AstrosolCheatUi::Text));
			}
		}
		const float Game = Tools->GetGameSpeed();
		for (int32 Index = 0; Index < GameSpeedLabels.Num(); ++Index)
		{
			if (GameSpeedLabels[Index])
			{
				const bool bMatch = FMath::IsNearlyEqual(Game, AstrosolCheatUi::GameSpeeds[Index], 0.01f);
				GameSpeedLabels[Index]->SetColorAndOpacity(FSlateColor(
					bMatch ? AstrosolCheatUi::Gold : AstrosolCheatUi::Text));
			}
		}
	}
}

void UAstrosolCheatWidget::SyncClearBackpackLabel()
{
	if (ClearBackpackLabel)
	{
		ClearBackpackLabel->SetText(FText::FromString(
			bClearArmed ? TEXT("Confirm clear") : TEXT("Clear backpack")));
		ClearBackpackLabel->SetColorAndOpacity(FSlateColor(
			bClearArmed ? AstrosolCheatUi::Gold : AstrosolCheatUi::Text));
	}
}

void UAstrosolCheatWidget::FillTeleportFromPlayer()
{
	UAstrosolDevToolsComponent* Tools = DevTools();
	if (!Tools || !TeleportXField || !TeleportYField || !TeleportZField)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat fill position"),
			TEXT("UAstrosolCheatWidget::FillTeleportFromPlayer"),
			TEXT("Dev tools or teleport fields are missing"));
		return;
	}
	const FVector Meters = Tools->GetPositionMeters();
	TeleportXField->SetText(FText::FromString(FormatMeters(Meters.X)));
	TeleportYField->SetText(FText::FromString(FormatMeters(Meters.Y)));
	TeleportZField->SetText(FText::FromString(FormatMeters(Meters.Z)));
	bTeleportEdited = false;
}

void UAstrosolCheatWidget::ApplyGiveAmountText(const FString& Text)
{
	int32 Parsed = 0;
	if (!ParseIntText(Text, Parsed) || Parsed <= 0)
	{
		if (GiveAmountField && !FieldIsBusy(GiveAmountField))
		{
			GiveAmountField->SetText(FText::FromString(FString::FromInt(GiveAmount)));
		}
		return;
	}
	GiveAmount = Parsed;
	if (GiveAmountField && !FieldIsBusy(GiveAmountField))
	{
		GiveAmountField->SetText(FText::FromString(FString::FromInt(GiveAmount)));
	}
}

void UAstrosolCheatWidget::ApplyTeleportField(UEditableTextBox* Field)
{
	if (!Field)
	{
		return;
	}
	float Parsed = 0.0f;
	if (!ParseFloatText(Field->GetText().ToString(), Parsed))
	{
		RefreshCheatMenu();
	}
}

UAstrosolDevToolsComponent* UAstrosolCheatWidget::DevTools() const
{
	return UAstrosolDevToolsComponent::Get(OwnerCharacter.Get());
}

UAstrosolInventoryComponent* UAstrosolCheatWidget::Inventory() const
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	return Character ? Character->GetInventory() : nullptr;
}

bool UAstrosolCheatWidget::FieldIsBusy(const UEditableTextBox* Field) const
{
	return Field && Field->HasKeyboardFocus();
}

bool UAstrosolCheatWidget::SliderIsBusy(const USlider* Slider, bool bHeld) const
{
	return bHeld || (Slider && Slider->HasMouseCapture());
}

EAstrosolDevStat UAstrosolCheatWidget::StatFromIndex(int32 StatIndex)
{
	if (StatIndex < 0 || StatIndex >= AstrosolDevFlags::StatCount)
	{
		return EAstrosolDevStat::Health;
	}
	return static_cast<EAstrosolDevStat>(StatIndex);
}

FString UAstrosolCheatWidget::FormatStat(float Value)
{
	if (FMath::Abs(Value - FMath::RoundToFloat(Value)) < 0.05f)
	{
		return FString::Printf(TEXT("%.0f"), Value);
	}
	return FString::Printf(TEXT("%.1f"), Value);
}

FString UAstrosolCheatWidget::FormatMeters(float Value)
{
	return FString::Printf(TEXT("%.2f"), Value);
}

bool UAstrosolCheatWidget::ParseFloatText(const FString& Text, float& OutValue)
{
	return LexTryParseString(OutValue, *Text.TrimStartAndEnd());
}

bool UAstrosolCheatWidget::ParseIntText(const FString& Text, int32& OutValue)
{
	return LexTryParseString(OutValue, *Text.TrimStartAndEnd());
}

void UAstrosolCheatWidget::SyncPauseAllLabel()
{
	if (PauseAllLabel)
	{
		PauseAllLabel->SetText(FText::FromString(
			AstrosolDevFlags::AllStatsPaused() ? TEXT("Unpause all") : TEXT("Pause all")));
	}
}

bool UAstrosolCheatWidget::HasFocusedStatField() const
{
	for (const TObjectPtr<UEditableTextBox>& Field : StatFields)
	{
		if (Field && Field->HasKeyboardFocus())
		{
			return true;
		}
	}
	const UEditableTextBox* Extra[] = {
		ItemSearchField,
		GiveAmountField,
		TeleportXField,
		TeleportYField,
		TeleportZField
	};
	for (const UEditableTextBox* Field : Extra)
	{
		if (Field && Field->HasKeyboardFocus())
		{
			return true;
		}
	}
	return false;
}

void UAstrosolCheatWidget::CommitFocusedStat()
{
	for (int32 Index = 0; Index < StatFields.Num(); ++Index)
	{
		UEditableTextBox* Field = StatFields[Index];
		if (Field && Field->HasKeyboardFocus())
		{
			ApplyStatText(Index, Field->GetText().ToString());
			return;
		}
	}
	if (GiveAmountField && GiveAmountField->HasKeyboardFocus())
	{
		ApplyGiveAmountText(GiveAmountField->GetText().ToString());
		return;
	}
	if (ItemSearchField && ItemSearchField->HasKeyboardFocus())
	{
		FilterItemList();
		return;
	}
	if (TeleportXField && TeleportXField->HasKeyboardFocus())
	{
		ApplyTeleportField(TeleportXField);
		return;
	}
	if (TeleportYField && TeleportYField->HasKeyboardFocus())
	{
		ApplyTeleportField(TeleportYField);
		return;
	}
	if (TeleportZField && TeleportZField->HasKeyboardFocus())
	{
		ApplyTeleportField(TeleportZField);
	}
}

void UAstrosolCheatWidget::RefreshCheatMenu()
{
	if (!bBuilt)
	{
		BuildCheatMenu();
	}

	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		if (Character)
		{
			AstrosolLogFailure(
				TEXT("AstrosolCheat refresh"),
				TEXT("UAstrosolCheatWidget::RefreshCheatMenu"),
				TEXT("Character is missing survival"));
		}
	}
	else
	{
		if (InstantCraftCheck)
		{
			InstantCraftCheck->SetIsChecked(AstrosolDevFlags::InstantCraft());
		}

		for (int32 Index = 0; Index < AstrosolDevFlags::StatCount; ++Index)
		{
			const EAstrosolDevStat Stat = StatFromIndex(Index);
			if (StatPauses.IsValidIndex(Index) && StatPauses[Index])
			{
				StatPauses[Index]->SetIsChecked(AstrosolDevFlags::StatIsPaused(Stat));
			}
			if (StatFields.IsValidIndex(Index) && StatFields[Index] && !StatFields[Index]->HasKeyboardFocus())
			{
				StatFields[Index]->SetText(FText::FromString(FormatStat(Stats->GetDevStat(Stat))));
			}
		}

		SyncPauseAllLabel();
	}

	if (InstantMineCheck)
	{
		InstantMineCheck->SetIsChecked(AstrosolDevFlags::InstantMine());
	}
	if (UnlimitedJetCheck)
	{
		UnlimitedJetCheck->SetIsChecked(AstrosolDevFlags::UnlimitedJet());
	}
	if (GiveAmountField && !FieldIsBusy(GiveAmountField))
	{
		GiveAmountField->SetText(FText::FromString(FString::FromInt(GiveAmount)));
	}

	PopulateItemList();
	SyncChoiceLabels();
	SyncClearBackpackLabel();
	SyncTabLabels();

	if (UAstrosolDevToolsComponent* Tools = DevTools())
	{
		if (FlyCheck)
		{
			FlyCheck->SetIsChecked(Tools->IsFlying());
		}
		if (NoclipCheck)
		{
			NoclipCheck->SetIsChecked(Tools->IsNoclip());
		}
		if (FlySpeedSlider && !SliderIsBusy(FlySpeedSlider, bFlySliderHeld))
		{
			FlySpeedSlider->SetMinValue(Tools->GetMinFlySpeed());
			FlySpeedSlider->SetMaxValue(Tools->GetMaxFlySpeed());
			FlySpeedSlider->SetValue(Tools->GetFlySpeed());
		}
		if (FlySpeedLabel && !SliderIsBusy(FlySpeedSlider, bFlySliderHeld))
		{
			FlySpeedLabel->SetText(FText::FromString(FString::Printf(TEXT("%.1f m/s"), Tools->GetFlySpeed())));
		}
		if (ClockLabel)
		{
			ClockLabel->SetText(FText::FromString(Tools->GetClockText()));
		}
		if (TimeSlider && !SliderIsBusy(TimeSlider, bTimeSliderHeld))
		{
			TimeSlider->SetValue(Tools->GetClockHours());
		}
		if (!bTeleportEdited && TeleportXField && TeleportYField && TeleportZField
			&& !FieldIsBusy(TeleportXField) && !FieldIsBusy(TeleportYField) && !FieldIsBusy(TeleportZField))
		{
			const FVector Meters = Tools->GetPositionMeters();
			TeleportXField->SetText(FText::FromString(FormatMeters(Meters.X)));
			TeleportYField->SetText(FText::FromString(FormatMeters(Meters.Y)));
			TeleportZField->SetText(FText::FromString(FormatMeters(Meters.Z)));
		}
		if (SeedLabel)
		{
			SeedLabel->SetText(FText::FromString(FString::FromInt(Tools->GetWorldSeed())));
		}
		if (ChunkGridCheck)
		{
			ChunkGridCheck->SetIsChecked(Tools->IsChunkGridShown());
		}
		if (InfoCheck)
		{
			InfoCheck->SetIsChecked(Tools->IsInfoShown());
		}
		if (HideHudCheck)
		{
			HideHudCheck->SetIsChecked(Tools->IsHudHidden());
		}
		if (HideHelmetCheck)
		{
			HideHelmetCheck->SetIsChecked(Tools->IsHelmetHidden());
		}
		if (StatusLabel)
		{
			StatusLabel->SetText(FText::FromString(Tools->GetStatus()));
		}
	}
	else if (StatusLabel)
	{
		StatusLabel->SetText(FText::GetEmpty());
	}
}

void UAstrosolCheatWidget::HandleInstantCraftChanged(bool bIsChecked)
{
	AstrosolDevFlags::SetInstantCraft(bIsChecked);
}

void UAstrosolCheatWidget::HandlePauseAll()
{
	if (AstrosolDevFlags::AllStatsPaused())
	{
		AstrosolDevFlags::UnpauseAllStats();
	}
	else
	{
		AstrosolDevFlags::PauseAllStats();
	}
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::HandleRefillAll()
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat refill all"),
			TEXT("UAstrosolCheatWidget::HandleRefillAll"),
			TEXT("No survival component to refill"));
		return;
	}
	Stats->DevRefillAll();
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::HandleEmptyAll()
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat empty all"),
			TEXT("UAstrosolCheatWidget::HandleEmptyAll"),
			TEXT("No survival component to empty"));
		return;
	}
	Stats->DevEmptyAll();
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::ApplyPause(int32 StatIndex, bool bPaused)
{
	AstrosolDevFlags::SetStatPaused(StatFromIndex(StatIndex), bPaused);
	SyncPauseAllLabel();
}

void UAstrosolCheatWidget::ApplyRefill(int32 StatIndex)
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat refill"),
			TEXT("UAstrosolCheatWidget::ApplyRefill"),
			TEXT("No survival component to refill"));
		return;
	}
	Stats->DevRefillStat(StatFromIndex(StatIndex));
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::ApplyEmpty(int32 StatIndex)
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat empty"),
			TEXT("UAstrosolCheatWidget::ApplyEmpty"),
			TEXT("No survival component to empty"));
		return;
	}
	Stats->DevEmptyStat(StatFromIndex(StatIndex));
	RefreshCheatMenu();
}

void UAstrosolCheatWidget::ApplyStatText(int32 StatIndex, const FString& Text)
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	UAstrosolSurvivalComponent* Stats = Character ? Character->GetSurvival() : nullptr;
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat set stat"),
			TEXT("UAstrosolCheatWidget::ApplyStatText"),
			TEXT("No survival component to set"));
		return;
	}

	const FString Cleaned = Text.TrimStartAndEnd();
	float Parsed = 0.0f;
	if (!LexTryParseString(Parsed, *Cleaned))
	{
		RefreshCheatMenu();
		return;
	}

	Stats->DevSetStat(StatFromIndex(StatIndex), Parsed);
	RefreshCheatMenu();
}
