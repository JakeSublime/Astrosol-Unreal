#include "AstrosolPauseWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolSave.h"
#include "AstrosolUi.h"
#include "Components/Slider.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Kismet/KismetSystemLibrary.h"

void UAstrosolPauseWidget::Build()
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	const FAstrosolUiKit Kit(WidgetTree, T.Accent);
	UCanvasPanel* Root = Kit.Make<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	UBorder* Backdrop = Kit.Make<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0, 0, 0, FMath::Max(T.BackdropOpacity, 0.5f)));
	UCanvasPanelSlot* BackSlot = Root->AddChildToCanvas(Backdrop);
	BackSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BackSlot->SetOffsets(FMargin(0.0f));

	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	UHorizontalBox* Header = Kit.Make<UHorizontalBox>();
	Add(Header, Kit.Sized(Kit.Panel(nullptr, Box(T.Accent, FLinearColor::Transparent, 0, 1), FMargin(0.0f)), 3, 22), FMargin(0, 0, 12, 0));
	UTextBlock* Title = Kit.Text(TEXT("PAUSED"), T.TitleSize, T.Text);
	Title->SetFont(Font(T.TitleSize, EAstrosolFont::Bold, 60));
	Add(Header, Title);
	Add(Column, Header, FMargin(0, 0, 0, 12));
	Add(Column, Kit.Divider(), FMargin(0, 0, 0, 18));
	Add(Column, Kit.Button(TEXT("Resume"), EAstrosolButtonLook::Primary, [this]()
	{
		if (AAstrosolCharacter* Player = Cast<AAstrosolCharacter>(GetOwningPlayerPawn())) Player->SetPauseMenuOpen(false);
	}), FMargin(0, 0, 0, 18));

	const float Sensitivity = AstrosolGameConfig::GetMouseSensitivity();
	UTextBlock* Value = nullptr;
	Add(Column, Kit.HeaderRow(TEXT("Mouse sensitivity"), Value), FMargin(0, 0, 0, 8));
	SensitivityText = Value;
	SetText(SensitivityText, FString::Printf(TEXT("%.2f"), Sensitivity));
	USlider* Slider = Kit.Make<USlider>();
	FSliderStyle Style = Slider->GetWidgetStyle();
	const FSlateBrush Bar = Box(T.Line, FLinearColor::Transparent, 0.0f, 2.0f);
	const FSlateBrush Thumb = Box(T.Accent, FLinearColor::Transparent, 0.0f, 7.0f);
	Style.SetNormalBarImage(Bar).SetHoveredBarImage(Bar).SetDisabledBarImage(Bar);
	Style.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb).SetDisabledThumbImage(Thumb);
	Style.NormalThumbImage.ImageSize = Style.HoveredThumbImage.ImageSize = Style.DisabledThumbImage.ImageSize = FVector2D(14, 14);
	Style.SetBarThickness(4.0f);
	Slider->SetWidgetStyle(Style);
	Slider->SetSliderBarColor(FLinearColor::White);
	Slider->SetSliderHandleColor(FLinearColor::White);
	Slider->IsFocusable = false;
	Slider->SetMinValue(AstrosolGameConfig::MouseSensitivityMin);
	Slider->SetMaxValue(AstrosolGameConfig::MouseSensitivityMax);
	Slider->SetStepSize(0.05f);
	Slider->SetValue(FMath::Clamp(Sensitivity, AstrosolGameConfig::MouseSensitivityMin, AstrosolGameConfig::MouseSensitivityMax));
	Slider->OnValueChanged.AddDynamic(this, &UAstrosolPauseWidget::HandleSensitivity);
	Slider->OnMouseCaptureEnd.AddDynamic(this, &UAstrosolPauseWidget::SaveSensitivity);
	Add(Column, Slider, FMargin(0, 0, 0, 20));
	Add(Column, Kit.Button(TEXT("Save"), EAstrosolButtonLook::Normal, [this]()
	{
		UAstrosolSaveSubsystem* Save = UAstrosolSaveSubsystem::Get(this);
		if (!Save || !Save->SaveNow())
		{
			AstrosolLogFailure(TEXT("AstrosolPause save"), TEXT("UAstrosolPauseWidget::Build"), TEXT("The pause menu could not write the save"));
			return;
		}
		Save->StartAutosave();
	}), FMargin(0, 0, 0, 10));
	Add(Column, Kit.Button(TEXT("Quit game"), EAstrosolButtonLook::Normal, [this]()
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}));

	UCanvasPanelSlot* S = Root->AddChildToCanvas(Kit.Frame(Kit.Sized(Column, 280), FMargin(T.Padding)));
	S->SetAnchors(FAnchors(0.5f, 0.5f));
	S->SetAlignment(FVector2D(0.5f, 0.5f));
	S->SetAutoSize(true);
}

void UAstrosolPauseWidget::HandleSensitivity(float Value)
{
	AstrosolGameConfig::SetMouseSensitivity(FMath::RoundToFloat(Value * 20.0f) / 20.0f);
	AstrosolUi::SetText(SensitivityText, FString::Printf(TEXT("%.2f"), AstrosolGameConfig::GetMouseSensitivity()));
}

void UAstrosolPauseWidget::SaveSensitivity()
{
	AstrosolGameConfig::SaveMouseSensitivity();
}
