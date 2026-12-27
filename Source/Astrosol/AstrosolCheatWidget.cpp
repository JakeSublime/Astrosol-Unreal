#include "AstrosolCheatWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolSurvivalComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/CheckBox.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Misc/DefaultValueHelper.h"
#include "Styling/SlateTypes.h"
#include "String/LexFromString.h"

namespace AstrosolCheatUi
{
	const FLinearColor Panel(0.04f, 0.045f, 0.05f, 1.0f);
	const FLinearColor Text(0.86f, 0.88f, 0.86f, 1.0f);
	const FLinearColor Muted(0.58f, 0.60f, 0.58f, 1.0f);
	const FLinearColor Gold(0.86f, 0.68f, 0.22f, 1.0f);
	const FLinearColor Field(0.05f, 0.055f, 0.06f, 1.0f);
	constexpr float LabelWidth = 108.0f;
	constexpr float FieldWidth = 72.0f;
	constexpr float ButtonWidth = 62.0f;
	constexpr float PanelWidth = 472.0f;
	constexpr float PanelHeight = 420.0f;
	constexpr float PanelLeft = 16.0f;
	constexpr float PanelTop = 40.0f;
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
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
	return Label;
}

UButton* UAstrosolCheatWidget::MakeTextButton(const FName& Name, const FString& Label, TObjectPtr<UTextBlock>* OutLabel)
{
	UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
	UTextBlock* Text = MakeLabel(Label, AstrosolCheatUi::Text, 12);
	if (!Button || !Text)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat button"),
			TEXT("UAstrosolCheatWidget::MakeTextButton"),
			TEXT("Failed to create a cheat menu button"));
		return nullptr;
	}
	Button->SetContent(Text);
	if (OutLabel)
	{
		*OutLabel = Text;
	}
	return Button;
}

UCheckBox* UAstrosolCheatWidget::MakePauseCheck(const FName& Name)
{
	UCheckBox* Check = WidgetTree->ConstructWidget<UCheckBox>(UCheckBox::StaticClass(), Name);
	if (!Check)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCheat pause"),
			TEXT("UAstrosolCheatWidget::MakePauseCheck"),
			TEXT("Failed to create a pause checkbox"));
		return nullptr;
	}
	return Check;
}

void UAstrosolCheatWidget::StyleField(UEditableTextBox* Field)
{
	if (!Field)
	{
		return;
	}

	Field->SetForegroundColor(AstrosolCheatUi::Text);
	FEditableTextBoxStyle Style = Field->GetWidgetStyle();
	Style.BackgroundImageNormal.TintColor = FSlateColor(AstrosolCheatUi::Field);
	Style.BackgroundImageHovered.TintColor = FSlateColor(AstrosolCheatUi::Field);
	Style.BackgroundImageFocused.TintColor = FSlateColor(FLinearColor(0.08f, 0.085f, 0.09f, 1.0f));
	Style.BackgroundImageReadOnly.TintColor = FSlateColor(AstrosolCheatUi::Field);
	Style.ForegroundColor = FSlateColor(AstrosolCheatUi::Text);
	Style.FocusedForegroundColor = FSlateColor(AstrosolCheatUi::Text);
	FSlateFontInfo Font = Style.TextStyle.Font;
	Font.Size = 13;
	Style.SetFont(Font);
	Field->SetWidgetStyle(Style);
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
	Panel->SetBrushColor(AstrosolCheatUi::Panel);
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
				TEXT("UAstrosolCheatWidget::BuildCheatMenu"),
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

	bBuilt = true;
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
		return;
	}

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
