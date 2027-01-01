#include "AstrosolMainMenuWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolSave.h"
#include "AstrosolUi.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Kismet/KismetSystemLibrary.h"

void UAstrosolMainMenuWidget::SetOwnerCharacter(AAstrosolCharacter* InCharacter)
{
	OwnerCharacter = InCharacter;
}

void UAstrosolMainMenuWidget::Build()
{
	using namespace AstrosolUi;
	const FAstrosolUiTheme& T = Theme();
	const FAstrosolUiKit Kit(WidgetTree, T.Accent);
	UCanvasPanel* Root = Kit.Make<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	UBorder* Backdrop = Kit.Make<UBorder>();
	Backdrop->SetBrushColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.92f));
	UCanvasPanelSlot* BackSlot = Root->AddChildToCanvas(Backdrop);
	BackSlot->SetAnchors(FAnchors(0, 0, 1, 1));
	BackSlot->SetOffsets(FMargin(0.0f));

	UVerticalBox* Column = Kit.Make<UVerticalBox>();
	UHorizontalBox* Header = Kit.Make<UHorizontalBox>();
	Add(Header, Kit.Sized(Kit.Panel(nullptr, Box(T.Accent, FLinearColor::Transparent, 0, 1), FMargin(0.0f)), 3, 22), FMargin(0, 0, 12, 0));
	UTextBlock* Title = Kit.Text(TEXT("ASTROSOL"), T.TitleSize, T.Text);
	Title->SetFont(Font(T.TitleSize, EAstrosolFont::Bold, 60));
	Add(Header, Title);
	Add(Column, Header, FMargin(0, 0, 0, 12));
	Add(Column, Kit.Divider(), FMargin(0, 0, 0, 18));

	Add(Column, Kit.Button(TEXT("New Game"), EAstrosolButtonLook::Primary, [this]()
	{
		if (AAstrosolCharacter* Player = OwnerCharacter.Get())
		{
			Player->StartNewGame();
		}
		else
		{
			AstrosolLogFailure(TEXT("AstrosolMainMenu new game"), TEXT("UAstrosolMainMenuWidget::Build"), TEXT("The player is missing"));
		}
	}), FMargin(0, 0, 0, 10));

	const bool bHasSave = UAstrosolSaveSubsystem::HasSaveFile();
	UAstrosolUiButton* LoadButton = Kit.Button(TEXT("Load Game"), EAstrosolButtonLook::Normal, [this]()
	{
		if (AAstrosolCharacter* Player = OwnerCharacter.Get())
		{
			Player->LoadSavedGame();
		}
		else
		{
			AstrosolLogFailure(TEXT("AstrosolMainMenu load game"), TEXT("UAstrosolMainMenuWidget::Build"), TEXT("The player is missing"));
		}
	});
	if (LoadButton && !bHasSave)
	{
		LoadButton->SetIsEnabled(false);
		LoadButton->SetRenderOpacity(0.4f);
	}
	Add(Column, LoadButton, FMargin(0, 0, 0, 10));

	UAstrosolUiButton* SettingsButton = Kit.Button(TEXT("Settings"), EAstrosolButtonLook::Quiet, []() {});
	if (SettingsButton)
	{
		SettingsButton->SetIsEnabled(false);
		SettingsButton->SetRenderOpacity(0.4f);
	}
	Add(Column, SettingsButton, FMargin(0, 0, 0, 10));

	Add(Column, Kit.Button(TEXT("Exit"), EAstrosolButtonLook::Normal, [this]()
	{
		UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
	}));

	UCanvasPanelSlot* S = Root->AddChildToCanvas(Kit.Frame(Kit.Sized(Column, 280), FMargin(T.Padding)));
	S->SetAnchors(FAnchors(0.5f, 0.5f));
	S->SetAlignment(FVector2D(0.5f, 0.5f));
	S->SetAutoSize(true);
}
