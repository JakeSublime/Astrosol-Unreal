#include "AstrosolHudWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemTypes.h"
#include "AstrosolUiIcons.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSurvivalComponent.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "AstrosolInventoryWidget.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "AstrosolItemDragOp.h"
#include "Components/Widget.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Input/Events.h"
#include "Input/DragAndDrop.h"
#include "Styling/SlateBrush.h"

namespace AstrosolHud
{
	const FLinearColor Panel(0.02f, 0.025f, 0.03f, 0.72f);
	const FLinearColor Text(0.78f, 0.82f, 0.78f, 1.0f);
	const FLinearColor Muted(0.52f, 0.56f, 0.54f, 1.0f);
	const FLinearColor Gold(0.86f, 0.68f, 0.22f, 1.0f);
	const FLinearColor Slot(0.04f, 0.045f, 0.05f, 0.88f);
	constexpr float RadsBarMax = 12.0f;
	constexpr float HotbarSlot = 72.0f;
	constexpr float HotbarIcon = 56.0f;

	const FLinearColor BarColors[] = {
		FLinearColor(0.78f, 0.18f, 0.16f, 1.0f),
		FLinearColor(0.86f, 0.48f, 0.16f, 1.0f),
		FLinearColor(0.28f, 0.52f, 0.86f, 1.0f),
		FLinearColor(0.45f, 0.82f, 0.86f, 1.0f),
		FLinearColor(0.38f, 0.78f, 0.32f, 1.0f),
		FLinearColor(0.62f, 0.86f, 0.22f, 1.0f),
		FLinearColor(0.55f, 0.62f, 0.28f, 1.0f)
	};

	const TCHAR* BarNames[] = {
		TEXT("Health"),
		TEXT("Hunger"),
		TEXT("Thirst"),
		TEXT("Oxygen"),
		TEXT("Suit energy"),
		TEXT("Rads/s"),
		TEXT("Dose")
	};
}

void UAstrosolHudWidget::SetOwnerCharacter(AAstrosolCharacter* InCharacter)
{
	OwnerCharacter = InCharacter;
	RefreshHud();
}

void UAstrosolHudWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	BuildHud();
	RefreshHud();
}

UTextBlock* UAstrosolHudWidget::MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size)
{
	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Label)
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud label"),
			TEXT("UAstrosolHudWidget::MakeLabel"),
			TEXT("Failed to create a HUD label"));
		return nullptr;
	}
	Label->SetText(FText::FromString(Text));
	Label->SetColorAndOpacity(FSlateColor(Color));
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Size;
	Label->SetFont(Font);
	return Label;
}

void UAstrosolHudWidget::BuildHud()
{
	if (bBuilt || !WidgetTree)
	{
		return;
	}

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("HudRoot"));
	if (!Root)
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud root"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the HUD canvas"));
		return;
	}
	WidgetTree->RootWidget = Root;
	Root->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

	constexpr int32 VignetteSize = 256;
	VignetteTexture = UTexture2D::CreateTransient(VignetteSize, VignetteSize, PF_B8G8R8A8);
	if (VignetteTexture && VignetteTexture->GetPlatformData() && VignetteTexture->GetPlatformData()->Mips.Num() > 0)
	{
		VignetteTexture->CompressionSettings = TC_EditorIcon;
		VignetteTexture->SRGB = true;
		VignetteTexture->LODGroup = TEXTUREGROUP_UI;
		FTexture2DMipMap& Mip = VignetteTexture->GetPlatformData()->Mips[0];
		FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		if (Pixels)
		{
			for (int32 Y = 0; Y < VignetteSize; ++Y)
			{
				for (int32 X = 0; X < VignetteSize; ++X)
				{
					const float U = (static_cast<float>(X) / static_cast<float>(VignetteSize - 1)) * 2.0f - 1.0f;
					const float V = (static_cast<float>(Y) / static_cast<float>(VignetteSize - 1)) * 2.0f - 1.0f;
					const float Dist = FMath::Sqrt(U * U + V * V);
					const float Edge = FMath::Clamp((Dist - 0.62f) / 0.58f, 0.0f, 1.0f);
					const float Alpha = Edge * Edge * 0.72f;
					Pixels[Y * VignetteSize + X] = FColor(0, 0, 0, static_cast<uint8>(Alpha * 255.0f));
				}
			}
			Mip.BulkData.Unlock();
			VignetteTexture->UpdateResource();
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolHud vignette"),
				TEXT("UAstrosolHudWidget::BuildHud"),
				TEXT("Could not lock the vignette texture pixels"));
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud vignette"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the vignette texture"));
	}

	if (VignetteTexture)
	{
		UImage* Vignette = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("Vignette"));
		if (Vignette)
		{
			Vignette->SetBrushFromTexture(VignetteTexture, false);
			Vignette->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* VignetteSlot = Root->AddChildToCanvas(Vignette))
			{
				VignetteSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
				VignetteSlot->SetOffsets(FMargin(0.0f));
			}
		}
	}

	if (UMaterialInterface* GlareParent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Astrosol/Sky/Materials/M_SunGlare.M_SunGlare")))
	{
		SunGlareMaterial = UMaterialInstanceDynamic::Create(GlareParent, this);
		SunGlareImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("SunGlare"));
		if (SunGlareMaterial && SunGlareImage)
		{
			SunGlareImage->SetBrushFromMaterial(SunGlareMaterial);
			SunGlareImage->SetVisibility(ESlateVisibility::Collapsed);
			if (UCanvasPanelSlot* GlareSlot = Root->AddChildToCanvas(SunGlareImage))
			{
				GlareSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
				GlareSlot->SetOffsets(FMargin(0.0f));
			}
		}
		else if (!bLoggedMissingGlareMaterial)
		{
			bLoggedMissingGlareMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolHud sun glare"),
				TEXT("UAstrosolHudWidget::BuildHud"),
				TEXT("Sun glare image or dynamic material failed to create"));
		}
	}
	else if (!bLoggedMissingGlareMaterial)
	{
		bLoggedMissingGlareMaterial = true;
		AstrosolLogFailure(
			TEXT("AstrosolHud sun glare"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("M_SunGlare failed to load"));
	}

	UCanvasPanel* Crosshair = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Crosshair"));
	if (Crosshair)
	{
		Crosshair->SetVisibility(ESlateVisibility::HitTestInvisible);
		const FLinearColor CrosshairColor(0.82f, 0.86f, 0.80f, 0.90f);
		auto AddBar = [&](const FName& Name, const FVector2D& Position, const FVector2D& Size)
		{
			UImage* Bar = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
			if (!Bar)
			{
				AstrosolLogFailure(
					TEXT("AstrosolHud crosshair"),
					TEXT("UAstrosolHudWidget::BuildHud"),
					TEXT("Failed to create a crosshair bar"));
				return;
			}
			Bar->SetColorAndOpacity(CrosshairColor);
			Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (UCanvasPanelSlot* BarSlot = Crosshair->AddChildToCanvas(Bar))
			{
				BarSlot->SetAnchors(FAnchors(0.0f, 0.0f));
				BarSlot->SetAlignment(FVector2D(0.0f, 0.0f));
				BarSlot->SetPosition(Position);
				BarSlot->SetSize(Size);
			}
		};
		AddBar(TEXT("CrosshairLeft"), FVector2D(0.0f, 6.0f), FVector2D(5.0f, 2.0f));
		AddBar(TEXT("CrosshairRight"), FVector2D(9.0f, 6.0f), FVector2D(5.0f, 2.0f));
		AddBar(TEXT("CrosshairUp"), FVector2D(6.0f, 0.0f), FVector2D(2.0f, 5.0f));
		AddBar(TEXT("CrosshairDown"), FVector2D(6.0f, 9.0f), FVector2D(2.0f, 5.0f));
		if (UCanvasPanelSlot* CrosshairSlot = Root->AddChildToCanvas(Crosshair))
		{
			CrosshairSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			CrosshairSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CrosshairSlot->SetPosition(FVector2D::ZeroVector);
			CrosshairSlot->SetSize(FVector2D(14.0f, 14.0f));
		}
		CrosshairRoot = Crosshair;
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud crosshair"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the center crosshair"));
	}

	FpsText = MakeLabel(TEXT("60.0"), AstrosolHud::Text, 12);
	if (FpsText)
	{
		FpsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* FpsSlot = Root->AddChildToCanvas(FpsText))
		{
			FpsSlot->SetAnchors(FAnchors(0.0f, 0.0f));
			FpsSlot->SetPosition(FVector2D(18.0f, 10.0f));
			FpsSlot->SetAutoSize(true);
		}
	}

	ClockText = MakeLabel(TEXT("06:00"), AstrosolHud::Text, 12);
	if (ClockText)
	{
		ClockText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* ClockSlot = Root->AddChildToCanvas(ClockText))
		{
			ClockSlot->SetAnchors(FAnchors(1.0f, 0.0f));
			ClockSlot->SetAlignment(FVector2D(1.0f, 0.0f));
			ClockSlot->SetPosition(FVector2D(-18.0f, 10.0f));
			ClockSlot->SetAutoSize(true);
		}
	}

	VersionText = MakeLabel(AstrosolGameConfig::GetDisplayVersion(), AstrosolHud::Muted, 11);
	if (VersionText)
	{
		VersionText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* VersionSlot = Root->AddChildToCanvas(VersionText))
		{
			VersionSlot->SetAnchors(FAnchors(0.0f, 1.0f));
			VersionSlot->SetAlignment(FVector2D(0.0f, 1.0f));
			VersionSlot->SetPosition(FVector2D(16.0f, -10.0f));
			VersionSlot->SetAutoSize(true);
		}
	}

	UBorder* StatsPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("StatsPanel"));
	UVerticalBox* StatsBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StatsBox"));
	if (StatsPanel && StatsBox)
	{
		StatsPanel->SetBrushColor(AstrosolHud::Panel);
		StatsPanel->SetPadding(FMargin(10.0f, 8.0f));
		StatsPanel->SetContent(StatsBox);
		StatsPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
		USizeBox* StatsSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("StatsSize"));
		if (StatsSize)
		{
			StatsSize->SetWidthOverride(280.0f);
			StatsSize->SetContent(StatsPanel);
			StatsSize->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		if (UCanvasPanelSlot* StatsSlot = Root->AddChildToCanvas(StatsSize ? static_cast<UWidget*>(StatsSize) : StatsPanel))
		{
			StatsSlot->SetAnchors(FAnchors(0.0f, 1.0f));
			StatsSlot->SetAlignment(FVector2D(0.0f, 1.0f));
			StatsSlot->SetPosition(FVector2D(16.0f, -36.0f));
			StatsSlot->SetAutoSize(true);
		}

		auto MakeFixed = [&](UWidget* Child, float Width, float Height) -> USizeBox*
		{
			USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			if (!Box)
			{
				return nullptr;
			}
			Box->SetWidthOverride(Width);
			Box->SetMinDesiredWidth(Width);
			Box->SetMaxDesiredWidth(Width);
			if (Height > 0.0f)
			{
				Box->SetHeightOverride(Height);
			}
			Box->SetContent(Child);
			return Box;
		};

		for (int32 Index = 0; Index < 7; ++Index)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			UTextBlock* Name = MakeLabel(AstrosolHud::BarNames[Index], AstrosolHud::Text, 11);
			USizeBox* BarBox = MakeFixed(nullptr, 118.0f, 10.0f);
			UProgressBar* Bar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass());
			UTextBlock* Value = MakeLabel(TEXT("0"), AstrosolHud::Text, 11);
			UTextBlock* Arrow = MakeLabel(TEXT(""), AstrosolHud::Muted, 11);
			if (!Row || !Name || !BarBox || !Bar || !Value || !Arrow)
			{
				continue;
			}
			Bar->SetPercent(1.0f);
			Bar->SetFillColorAndOpacity(AstrosolHud::BarColors[Index]);
			BarBox->SetContent(Bar);
			Value->SetJustification(ETextJustify::Right);
			USizeBox* NameBox = MakeFixed(Name, 78.0f, 0.0f);
			USizeBox* ValueBox = MakeFixed(Value, 36.0f, 0.0f);
			USizeBox* ArrowBox = MakeFixed(Arrow, 16.0f, 0.0f);
			if (!NameBox || !ValueBox || !ArrowBox)
			{
				continue;
			}
			if (UHorizontalBoxSlot* NameSlot = Row->AddChildToHorizontalBox(NameBox))
			{
				NameSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
				NameSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UHorizontalBoxSlot* BarSlot = Row->AddChildToHorizontalBox(BarBox))
			{
				BarSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(ValueBox))
			{
				ValueSlot->SetPadding(FMargin(8.0f, 0.0f, 0.0f, 0.0f));
				ValueSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UHorizontalBoxSlot* ArrowSlot = Row->AddChildToHorizontalBox(ArrowBox))
			{
				ArrowSlot->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 0.0f));
				ArrowSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UVerticalBoxSlot* RowSlot = StatsBox->AddChildToVerticalBox(Row))
			{
				RowSlot->SetPadding(FMargin(0.0f, 1.0f));
			}
			StatBars.Add(Bar);
			StatValues.Add(Value);
			StatArrows.Add(Arrow);
		}

		auto AddReadout = [&](const FString& Prefix, TObjectPtr<UTextBlock>& OutText, TObjectPtr<UTextBlock>& OutArrow)
		{
			UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
			OutText = MakeLabel(Prefix, AstrosolHud::Text, 11);
			OutArrow = MakeLabel(TEXT(""), AstrosolHud::Muted, 11);
			USizeBox* TextBox = MakeFixed(OutText, 228.0f, 0.0f);
			USizeBox* ArrowBox = MakeFixed(OutArrow, 16.0f, 0.0f);
			if (!Row || !OutText || !OutArrow || !TextBox || !ArrowBox)
			{
				return;
			}
			Row->AddChildToHorizontalBox(TextBox);
			if (UHorizontalBoxSlot* ArrowSlot = Row->AddChildToHorizontalBox(ArrowBox))
			{
				ArrowSlot->SetPadding(FMargin(4.0f, 0.0f, 0.0f, 0.0f));
			}
			if (UVerticalBoxSlot* RowSlot = StatsBox->AddChildToVerticalBox(Row))
			{
				RowSlot->SetPadding(FMargin(0.0f, 2.0f, 0.0f, 0.0f));
			}
		};
		AddReadout(TEXT("Exposure  0°C"), ExposureText, ExposureArrow);
		AddReadout(TEXT("Core  37°C"), CoreText, CoreArrow);
		AddReadout(TEXT("Alt  0 m"), AltText, AltArrow);
	}

	UHorizontalBox* Hotbar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("Hotbar"));
	if (Hotbar)
	{
		if (UCanvasPanelSlot* HotbarSlot = Root->AddChildToCanvas(Hotbar))
		{
			HotbarSlot->SetAnchors(FAnchors(0.5f, 1.0f));
			HotbarSlot->SetAlignment(FVector2D(0.5f, 1.0f));
			HotbarSlot->SetPosition(FVector2D(0.0f, -22.0f));
			HotbarSlot->SetAutoSize(true);
		}

		for (int32 Index = 0; Index < AstrosolItems::HotbarSlots; ++Index)
		{
			UVerticalBox* SlotColumn = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
			USizeBox* SlotSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
			UBorder* SlotBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			UBorder* SlotInner = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			UOverlay* SlotOverlay = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass());
			UImage* Icon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
			UTextBlock* Count = MakeLabel(TEXT(""), AstrosolHud::Text, 10);
			UTextBlock* Number = MakeLabel(FString::FromInt(Index + 1), AstrosolHud::Muted, 10);
			if (!SlotColumn || !SlotSize || !SlotBorder || !SlotInner || !SlotOverlay || !Icon || !Count || !Number)
			{
				continue;
			}
			SlotSize->SetWidthOverride(AstrosolHud::HotbarSlot);
			SlotSize->SetHeightOverride(AstrosolHud::HotbarSlot);
			SlotSize->SetVisibility(ESlateVisibility::Visible);
			SlotBorder->SetPadding(FMargin(2.0f));
			SlotBorder->SetBrushColor(AstrosolHud::Slot);
			SlotBorder->SetVisibility(ESlateVisibility::Visible);
			SlotInner->SetPadding(FMargin(4.0f));
			SlotInner->SetBrushColor(AstrosolHud::Slot);
			if (UOverlaySlot* IconSlot = SlotOverlay->AddChildToOverlay(Icon))
			{
				IconSlot->SetHorizontalAlignment(HAlign_Center);
				IconSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UOverlaySlot* CountOverlaySlot = SlotOverlay->AddChildToOverlay(Count))
			{
				CountOverlaySlot->SetHorizontalAlignment(HAlign_Right);
				CountOverlaySlot->SetVerticalAlignment(VAlign_Top);
				CountOverlaySlot->SetPadding(FMargin(0.0f, 2.0f, 3.0f, 0.0f));
			}
			SlotInner->SetContent(SlotOverlay);
			SlotBorder->SetContent(SlotInner);
			SlotSize->SetContent(SlotBorder);
			SlotColumn->AddChildToVerticalBox(SlotSize);
			if (UVerticalBoxSlot* NumberSlot = SlotColumn->AddChildToVerticalBox(Number))
			{
				NumberSlot->SetHorizontalAlignment(HAlign_Center);
			}
			if (UHorizontalBoxSlot* BoxSlot = Hotbar->AddChildToHorizontalBox(SlotColumn))
			{
				BoxSlot->SetPadding(FMargin(3.0f, 0.0f));
			}
			HotbarBorders.Add(SlotBorder);
			HotbarHitTargets.Add(SlotSize);
			HotbarIcons.Add(Icon);
			HotbarCounts.Add(Count);
		}
	}

	UBorder* GroxPanel = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("GroxPanel"));
	UVerticalBox* GroxBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GroxBox"));
	if (GroxPanel && GroxBox)
	{
		GroxPanel->SetBrushColor(AstrosolHud::Panel);
		GroxPanel->SetPadding(FMargin(12.0f, 8.0f));
		GroxPanel->SetContent(GroxBox);
		GroxPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UTextBlock* GroxTitle = MakeLabel(TEXT("GROX"), AstrosolHud::Gold, 11))
		{
			GroxBox->AddChildToVerticalBox(GroxTitle);
		}
		const TCHAR* Lines[] = {
			TEXT("Partial boot. Survival protocols online. Life"),
			TEXT("support is my priority."),
			TEXT("Sun clear of the horizon."),
			TEXT("Daylight. Stellar radiation is up. Keep"),
			TEXT("exposure short.")
		};
		for (const TCHAR* Line : Lines)
		{
			if (UTextBlock* GroxLine = MakeLabel(Line, AstrosolHud::Text, 11))
			{
				GroxBox->AddChildToVerticalBox(GroxLine);
			}
		}
		if (UCanvasPanelSlot* GroxSlot = Root->AddChildToCanvas(GroxPanel))
		{
			GroxSlot->SetAnchors(FAnchors(1.0f, 1.0f));
			GroxSlot->SetAlignment(FVector2D(1.0f, 1.0f));
			GroxSlot->SetPosition(FVector2D(-16.0f, -28.0f));
			GroxSlot->SetAutoSize(true);
		}
	}

	bBuilt = true;
}

void UAstrosolHudWidget::SetArrow(UTextBlock* Arrow, float Current, float Previous, float Deadband)
{
	if (!Arrow)
	{
		return;
	}
	if (!bHavePrevious || FMath::Abs(Current - Previous) <= Deadband)
	{
		Arrow->SetText(FText::GetEmpty());
		return;
	}
	Arrow->SetText(FText::FromString(Current > Previous ? TEXT("↑") : TEXT("↓")));
}

int32 UAstrosolHudWidget::HotbarIndexAtScreenPosition(const FVector2D& ScreenPosition) const
{
	for (int32 Index = 0; Index < HotbarHitTargets.Num(); ++Index)
	{
		if (HotbarHitTargets[Index] && HotbarHitTargets[Index]->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return Index;
		}
	}
	for (int32 Index = 0; Index < HotbarBorders.Num(); ++Index)
	{
		if (HotbarBorders[Index] && HotbarBorders[Index]->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

void UAstrosolHudWidget::RefreshHotbarAssignUi()
{
	RefreshHud();
	TArray<UUserWidget*> InventoryWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(this, InventoryWidgets, UAstrosolInventoryWidget::StaticClass(), false);
	for (UUserWidget* Widget : InventoryWidgets)
	{
		if (UAstrosolInventoryWidget* InventoryWidget = Cast<UAstrosolInventoryWidget>(Widget))
		{
			InventoryWidget->RefreshInventory();
		}
	}
}

FReply UAstrosolHudWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	if (Character && Character->IsInventoryOpen() && InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
	{
		const int32 Index = HotbarIndexAtScreenPosition(InMouseEvent.GetScreenSpacePosition());
		if (Index != INDEX_NONE)
		{
			if (UAstrosolInventoryComponent* Inventory = Character->GetInventory())
			{
				Inventory->ClearHotbarSlot(Index);
				RefreshHotbarAssignUi();
				return FReply::Handled();
			}
		}
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

bool UAstrosolHudWidget::NativeOnDragOver(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	return Cast<UAstrosolItemDragOp>(InOperation) != nullptr;
}

bool UAstrosolHudWidget::NativeOnDrop(
	const FGeometry& InGeometry,
	const FDragDropEvent& InDragDropEvent,
	UDragDropOperation* InOperation)
{
	UAstrosolItemDragOp* Drag = Cast<UAstrosolItemDragOp>(InOperation);
	AAstrosolCharacter* Character = OwnerCharacter.Get();
	if (!Drag || !Character || !Character->IsInventoryOpen())
	{
		return false;
	}

	const int32 Index = HotbarIndexAtScreenPosition(InDragDropEvent.GetScreenSpacePosition());
	if (Index == INDEX_NONE)
	{
		return false;
	}

	UAstrosolInventoryComponent* Inventory = Character->GetInventory();
	if (!Inventory)
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud hotbar drop"),
			TEXT("UAstrosolHudWidget::NativeOnDrop"),
			TEXT("Hotbar drop had no inventory to assign"));
		return false;
	}

	if (Drag->SourceKind == EAstrosolSlotKind::Backpack)
	{
		Inventory->AssignHotbarFromBackpack(Drag->SourceIndex, Index);
		RefreshHotbarAssignUi();
		return true;
	}
	if (Drag->ItemId != EAstrosolItemId::None)
	{
		Inventory->AssignHotbarItem(Index, Drag->ItemId);
		RefreshHotbarAssignUi();
		return true;
	}
	return false;
}

void UAstrosolHudWidget::ApplySunGlare(const FVector2D& SunUV, float Strength, float Aspect)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	if (!SunGlareImage || !SunGlareMaterial)
	{
		if (!bLoggedMissingGlareMaterial)
		{
			bLoggedMissingGlareMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolHud sun glare"),
				TEXT("UAstrosolHudWidget::ApplySunGlare"),
				TEXT("Sun glare overlay is missing, so the look-at-sun wash cannot draw"));
		}
		return;
	}

	SunGlareMaterial->SetVectorParameterValue(TEXT("SunUV"), FLinearColor(SunUV.X, SunUV.Y, 0.0f, 0.0f));
	SunGlareMaterial->SetScalarParameterValue(TEXT("Strength"), Strength);
	SunGlareMaterial->SetScalarParameterValue(TEXT("Aspect"), Aspect);
	SunGlareImage->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAstrosolHudWidget::HideSunGlare()
{
	if (SunGlareMaterial)
	{
		SunGlareMaterial->SetScalarParameterValue(TEXT("Strength"), 0.0f);
	}
	if (SunGlareImage)
	{
		SunGlareImage->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UAstrosolHudWidget::RefreshHud()
{
	if (!bBuilt)
	{
		BuildHud();
	}

	AAstrosolCharacter* Character = OwnerCharacter.Get();
	if (!Character)
	{
		return;
	}

	if (CrosshairRoot)
	{
		const bool bHideCrosshair = Character->IsInventoryOpen() || Character->IsCheatMenuOpen();
		CrosshairRoot->SetVisibility(bHideCrosshair ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	const UAstrosolSurvivalComponent* Stats = Character->GetSurvival();
	const UAstrosolInventoryComponent* Inventory = Character->GetInventory();
	if (!Stats || !Inventory)
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud refresh"),
			TEXT("UAstrosolHudWidget::RefreshHud"),
			TEXT("Character is missing survival or inventory"));
		return;
	}

	if (UWorld* World = GetWorld())
	{
		const float Delta = World->GetDeltaSeconds();
		if (FpsText && Delta > 0.0f)
		{
			FpsText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), 1.0f / Delta)));
		}
		for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
		{
			if (ClockText)
			{
				ClockText->SetText(FText::FromString(It->GetClockText()));
			}
			break;
		}
	}

	const float Values[7] = {
		Stats->GetHealth(),
		Stats->GetHunger(),
		Stats->GetThirst(),
		Stats->GetOxygen(),
		Stats->GetSuitEnergy(),
		Stats->GetRadsPerSecond(),
		Stats->GetRadiationDose()
	};
	const float Maxima[7] = { 100.0f, 100.0f, 100.0f, 100.0f, 100.0f, AstrosolHud::RadsBarMax, 100.0f };

	for (int32 Index = 0; Index < 7; ++Index)
	{
		if (StatBars.IsValidIndex(Index) && StatBars[Index])
		{
			StatBars[Index]->SetPercent(FMath::Clamp(Values[Index] / Maxima[Index], 0.0f, 1.0f));
		}
		if (StatValues.IsValidIndex(Index) && StatValues[Index])
		{
			const FString Text = Index == 5
				? FString::Printf(TEXT("%.1f"), Values[Index])
				: FString::Printf(TEXT("%.0f"), Values[Index]);
			StatValues[Index]->SetText(FText::FromString(Text));
		}
		if (StatArrows.IsValidIndex(Index))
		{
			SetArrow(StatArrows[Index], Values[Index], PreviousStats[Index], Index == 5 ? 0.05f : 0.02f);
		}
		PreviousStats[Index] = Values[Index];
	}

	if (ExposureText)
	{
		ExposureText->SetText(FText::FromString(FString::Printf(TEXT("Exposure  %.0f°C"), Stats->GetExposureTempC())));
	}
	if (CoreText)
	{
		CoreText->SetText(FText::FromString(FString::Printf(TEXT("Core  %.0f°C"), Stats->GetCoreTempC())));
	}
	if (AltText)
	{
		AltText->SetText(FText::FromString(FString::Printf(TEXT("Alt  %.0f m"), Stats->GetElevationMeters())));
	}
	SetArrow(ExposureArrow, Stats->GetExposureTempC(), PreviousStats[7], 0.01f);
	SetArrow(CoreArrow, Stats->GetCoreTempC(), PreviousStats[8], 0.01f);
	SetArrow(AltArrow, Stats->GetElevationMeters(), PreviousStats[9], 0.05f);
	PreviousStats[7] = Stats->GetExposureTempC();
	PreviousStats[8] = Stats->GetCoreTempC();
	PreviousStats[9] = Stats->GetElevationMeters();
	bHavePrevious = true;

	const TArray<EAstrosolItemId>& Hotbar = Inventory->GetHotbar();
	for (int32 Index = 0; Index < HotbarBorders.Num(); ++Index)
	{
		const EAstrosolItemId Id = Hotbar.IsValidIndex(Index) ? Hotbar[Index] : EAstrosolItemId::None;
		const int32 Count = Inventory->CountItem(Id);
		if (HotbarIcons.IsValidIndex(Index) && HotbarIcons[Index])
		{
			if (Id == EAstrosolItemId::None)
			{
				HotbarIcons[Index]->SetVisibility(ESlateVisibility::Hidden);
			}
			else
			{
				if (UTexture2D* Texture = AstrosolLoadItemIcon(Id))
				{
					HotbarIcons[Index]->SetBrushFromTexture(Texture, false);
					FSlateBrush Brush = HotbarIcons[Index]->GetBrush();
					Brush.ImageSize = FVector2D(AstrosolHud::HotbarIcon, AstrosolHud::HotbarIcon);
					HotbarIcons[Index]->SetBrush(Brush);
					HotbarIcons[Index]->SetVisibility(ESlateVisibility::HitTestInvisible);
				}
				else
				{
					AstrosolLogFailure(
						TEXT("AstrosolHud icon"),
						TEXT("UAstrosolHudWidget::RefreshHud"),
						FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(Id)));
					HotbarIcons[Index]->SetVisibility(ESlateVisibility::Hidden);
				}
			}
		}
		if (HotbarCounts.IsValidIndex(Index) && HotbarCounts[Index])
		{
			HotbarCounts[Index]->SetText(Id == EAstrosolItemId::None || Count <= 0
				? FText::GetEmpty()
				: FText::FromString(FString::FromInt(Count)));
		}
		if (HotbarBorders.IsValidIndex(Index) && HotbarBorders[Index])
		{
			const bool bSelected = Inventory->GetSelectedHotbar() == Index;
			HotbarBorders[Index]->SetBrushColor(bSelected ? AstrosolHud::Gold : AstrosolHud::Slot);
			HotbarBorders[Index]->SetPadding(FMargin(bSelected ? 2.0f : 1.0f));
		}
	}
}
