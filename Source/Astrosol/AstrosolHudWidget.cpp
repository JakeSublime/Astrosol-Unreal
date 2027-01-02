#include "AstrosolHudWidget.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemTypes.h"
#include "AstrosolUiIcons.h"
#include "AstrosolUi.h"
#include "AstrosolSurvivalComponent.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Widget.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateBrush.h"
#include "TextureResource.h"

namespace AstrosolHud
{
	FLinearColor Panel, Text, Muted, Gold, Slot;
	void LoadTheme()
	{
		const FAstrosolUiTheme& T = AstrosolUi::Theme();
		Panel = AstrosolUi::Alpha(T.Panel, T.HudOpacity);
		Text = T.Text;
		Muted = T.Muted;
		Gold = T.Accent;
		Slot = AstrosolUi::Alpha(T.Slot, T.HudOpacity);
	}
	constexpr float HotbarSlot = 72.0f;
	constexpr float HotbarIcon = 56.0f;
	const FLinearColor Caution(1.0f, 0.38f, 0.03f, 1.0f);
	const FLinearColor Harm(1.0f, 0.06f, 0.04f, 1.0f);
	const FLinearColor Interact(0.12f, 0.82f, 0.95f, 1.0f);
	const FLinearColor Minor(0.96f, 0.97f, 0.95f, 1.0f);
	constexpr float WarningSize = 22.0f;
	constexpr float WarningAboveCrosshair = 16.0f;
	constexpr float BuriedHintY = -22.0f;
	constexpr float BuriedHintClearY = -44.0f;
	constexpr float JumpJetGaugeRadius = 17.0f;
	constexpr float JumpJetGaugeThickness = 3.0f;
	constexpr float JumpJetMarkY = 24.0f;
	constexpr float InteractPromptY = 28.0f;
	constexpr float InteractPromptGaugeY = 50.0f;
	constexpr int32 JumpJetArcSteps = 28;
	const FLinearColor JumpJetTrack(1.0f, 1.0f, 1.0f, 0.18f);
	const FLinearColor JumpJetWhite(0.94f, 0.96f, 0.92f, 0.95f);
	const FLinearColor JumpJetOrange(1.0f, 0.55f, 0.08f, 0.95f);
	const FLinearColor JumpJetRed(1.0f, 0.12f, 0.08f, 0.95f);

	/** White outline triangle and exclamation mark on a clear background, tinted when shown. */
	UTexture2D* MakeWarningTexture()
	{
		constexpr int32 Size = 128;
		UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
		{
			return nullptr;
		}
		Texture->CompressionSettings = TC_EditorIcon;
		Texture->SRGB = true;
		Texture->LODGroup = TEXTUREGROUP_UI;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		if (!Pixels)
		{
			return nullptr;
		}
		const FVector2f Corners[3] = { FVector2f(64.0f, 20.0f), FVector2f(112.0f, 106.0f), FVector2f(16.0f, 106.0f) };
		auto ToSegment = [](const FVector2f& P, const FVector2f& A, const FVector2f& B)
		{
			const FVector2f AB = B - A;
			const float T = FMath::Clamp(FVector2f::DotProduct(P - A, AB) / AB.SizeSquared(), 0.0f, 1.0f);
			return (P - (A + AB * T)).Size();
		};
		for (int32 Y = 0; Y < Size; ++Y)
		{
			for (int32 X = 0; X < Size; ++X)
			{
				const FVector2f P(X + 0.5f, Y + 0.5f);
				float Edge = TNumericLimits<float>::Max();
				bool bInside = true;
				for (int32 I = 0; I < 3; ++I)
				{
					const FVector2f A = Corners[I];
					const FVector2f B = Corners[(I + 1) % 3];
					Edge = FMath::Min(Edge, ToSegment(P, A, B));
					bInside &= FVector2f::CrossProduct(B - A, P - A) >= 0.0f;
				}
				// Signed distance to the rounded triangle, negative inside.
				const float D = (bInside ? -Edge : Edge) - 10.0f;
				const float Mark = FMath::Min(
					ToSegment(P, FVector2f(64.0f, 48.0f), FVector2f(64.0f, 76.0f)) - 6.5f,
					(P - FVector2f(64.0f, 96.0f)).Size() - 7.0f);
				const float Rim = FMath::Abs(D + 5.5f) - 5.5f;
				const float Cover = FMath::Clamp(0.5f - FMath::Min(Rim, Mark) / 3.0f, 0.0f, 1.0f);
				Pixels[Y * Size + X] = FColor(255, 255, 255, static_cast<uint8>(Cover * 255.0f));
			}
		}
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}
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

bool UAstrosolHudWidget::CrosshairIsHidden() const
{
	if (const AAstrosolCharacter* Character = OwnerCharacter.Get())
	{
		return Character->IsInventoryOpen() || Character->IsCheatMenuOpen() || Character->IsPauseMenuOpen();
	}
	return CrosshairRoot && CrosshairRoot->GetVisibility() == ESlateVisibility::Collapsed;
}

void UAstrosolHudWidget::PlaceInteractPrompt()
{
	if (!InteractPromptText)
	{
		return;
	}
	UCanvasPanelSlot* PromptSlot = Cast<UCanvasPanelSlot>(InteractPromptText->Slot);
	if (!PromptSlot)
	{
		return;
	}
	const bool bClearGauge = bJumpJetGaugeShown && !CrosshairIsHidden();
	const float Y = bClearGauge ? AstrosolHud::InteractPromptGaugeY : AstrosolHud::InteractPromptY;
	if (!FMath::IsNearlyEqual(PromptSlot->GetPosition().Y, Y))
	{
		PromptSlot->SetPosition(FVector2D(0.0f, Y));
	}
}

void UAstrosolHudWidget::PlaceBuriedHint()
{
	if (!BuriedBoulderText)
	{
		return;
	}
	UCanvasPanelSlot* BuriedSlot = Cast<UCanvasPanelSlot>(BuriedBoulderText->Slot);
	if (!BuriedSlot)
	{
		return;
	}
	const bool bClearWarning = WarningIcon
		&& WarningIcon->GetVisibility() != ESlateVisibility::Collapsed
		&& !CrosshairIsHidden();
	const float Y = bClearWarning ? AstrosolHud::BuriedHintClearY : AstrosolHud::BuriedHintY;
	if (!FMath::IsNearlyEqual(BuriedSlot->GetPosition().Y, Y))
	{
		BuriedSlot->SetPosition(FVector2D(0.0f, Y));
	}
}

void UAstrosolHudWidget::PlaceWarningIcon()
{
	if (!WarningIcon)
	{
		return;
	}
	UCanvasPanelSlot* WarningSlot = Cast<UCanvasPanelSlot>(WarningIcon->Slot);
	if (!WarningSlot)
	{
		return;
	}
	const FVector2D Wanted(0.0f, -AstrosolHud::WarningAboveCrosshair);
	if (!WarningSlot->GetPosition().Equals(Wanted))
	{
		WarningSlot->SetPosition(Wanted);
	}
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
	Label->SetFont(AstrosolUi::Font(Size + 1, EAstrosolFont::Medium));
	Label->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Label->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f));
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
	AstrosolHud::LoadTheme();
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
			Bar->SetColorAndOpacity(bInteractReady ? AstrosolHud::Interact : CrosshairColor);
			Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
			CrosshairBars.Add(Bar);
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

	BuriedBoulderText = MakeLabel(TEXT(""), AstrosolHud::Text, 11);
	if (BuriedBoulderText)
	{
		BuriedBoulderText->SetJustification(ETextJustify::Center);
		BuriedBoulderText->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* BuriedSlot = Root->AddChildToCanvas(BuriedBoulderText))
		{
			BuriedSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			BuriedSlot->SetAlignment(FVector2D(0.5f, 1.0f));
			BuriedSlot->SetPosition(FVector2D(0.0f, AstrosolHud::BuriedHintY));
			BuriedSlot->SetAutoSize(true);
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud buried boulder"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the buried-boulder hint above the crosshair"));
	}

	InteractPromptText = MakeLabel(TEXT(""), AstrosolHud::Text, 14);
	if (InteractPromptText)
	{
		InteractPromptText->SetJustification(ETextJustify::Center);
		InteractPromptText->SetShadowOffset(FVector2D(1.0f, 1.0f));
		InteractPromptText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
		InteractPromptText->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* PromptSlot = Root->AddChildToCanvas(InteractPromptText))
		{
			PromptSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			PromptSlot->SetAlignment(FVector2D(0.5f, 0.0f));
			PromptSlot->SetPosition(FVector2D(0.0f, 28.0f));
			PromptSlot->SetAutoSize(true);
		}
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud interact prompt"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the interaction prompt below the crosshair"));
	}

	FpsText = MakeLabel(TEXT("60.0"), AstrosolHud::Text, 12);
	if (FpsText)
	{
		FpsText->SetFont(AstrosolUi::Font(11, EAstrosolFont::Numbers));
		FpsText->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* FpsSlot = Root->AddChildToCanvas(FpsText))
		{
			FpsSlot->SetAnchors(FAnchors(0.0f, 0.0f));
			FpsSlot->SetPosition(FVector2D(18.0f, 10.0f));
			FpsSlot->SetAutoSize(true);
		}
	}

	DebugInfoText = MakeLabel(TEXT(""), AstrosolHud::Text, 11);
	if (DebugInfoText)
	{
		DebugInfoText->SetFont(AstrosolUi::Font(10, EAstrosolFont::Numbers));
		DebugInfoText->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* DebugSlot = Root->AddChildToCanvas(DebugInfoText))
		{
			DebugSlot->SetAnchors(FAnchors(0.0f, 0.0f));
			DebugSlot->SetPosition(FVector2D(18.0f, 34.0f));
			DebugSlot->SetAutoSize(true);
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

	Limits = FAstrosolVitalLimits::Load();
	WarningTexture = AstrosolHud::MakeWarningTexture();
	WarningIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("WarningIcon"));
	if (WarningIcon && WarningTexture)
	{
		WarningIcon->SetBrushFromTexture(WarningTexture, false);
		WarningIcon->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* WarningSlot = Root->AddChildToCanvas(WarningIcon))
		{
			WarningSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			WarningSlot->SetAlignment(FVector2D(0.5f, 1.0f));
			WarningSlot->SetPosition(FVector2D(0.0f, -AstrosolHud::WarningAboveCrosshair));
			WarningSlot->SetSize(FVector2D(AstrosolHud::WarningSize, AstrosolHud::WarningSize));
		}
	}
	else
	{
		WarningIcon = nullptr;
		AstrosolLogFailure(TEXT("AstrosolHud warnings"), TEXT("UAstrosolHudWidget::BuildHud"), TEXT("Failed to create the warning triangle"));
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
			SlotBorder->SetPadding(FMargin(1.0f));
			SlotBorder->SetBrush(AstrosolUi::SlotBrush(false, AstrosolHud::Gold, AstrosolHud::Slot.A));
			SlotBorder->SetVisibility(ESlateVisibility::Visible);
			SlotInner->SetPadding(FMargin(2.0f));
			SlotInner->SetBrushColor(FLinearColor::Transparent);
			Count->SetFont(AstrosolUi::Font(10, EAstrosolFont::Numbers));
			Number->SetFont(AstrosolUi::Font(9, EAstrosolFont::Numbers));
			Number->SetColorAndOpacity(FSlateColor(AstrosolHud::Text));
			if (UOverlaySlot* IconSlot = SlotOverlay->AddChildToOverlay(Icon))
			{
				IconSlot->SetHorizontalAlignment(HAlign_Center);
				IconSlot->SetVerticalAlignment(VAlign_Center);
			}
			if (UOverlaySlot* CountOverlaySlot = SlotOverlay->AddChildToOverlay(Count))
			{
				CountOverlaySlot->SetHorizontalAlignment(HAlign_Right);
				CountOverlaySlot->SetVerticalAlignment(VAlign_Bottom);
				CountOverlaySlot->SetPadding(FMargin(0.0f, 0.0f, 3.0f, 0.0f));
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
		const FAstrosolUiTheme& GroxTheme = AstrosolUi::Theme();
		GroxPanel->SetBrush(AstrosolUi::Box(AstrosolUi::Alpha(GroxTheme.Panel, GroxTheme.GroxOpacity),
			AstrosolUi::Alpha(GroxTheme.Line, GroxTheme.Line.A * FMath::Min(GroxTheme.GroxOpacity / FMath::Max(GroxTheme.HudOpacity, 0.01f), 1.0f)), 1.0f));
		GroxPanel->SetPadding(FMargin(12.0f, 8.0f));
		GroxPanel->SetContent(GroxBox);
		GroxPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UTextBlock* GroxTitle = MakeLabel(TEXT("GROX"), AstrosolHud::Gold, 11))
		{
			GroxTitle->SetFont(AstrosolUi::Font(12, EAstrosolFont::Bold, 80));
			GroxBox->AddChildToVerticalBox(GroxTitle)->SetPadding(FMargin(0, 0, 0, 4));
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
		GroxNoticeText = MakeLabel(TEXT(""), AstrosolHud::Text, 11);
		if (GroxNoticeText)
		{
			GroxNoticeText->SetAutoWrapText(true);
			GroxNoticeText->SetVisibility(ESlateVisibility::Collapsed);
			GroxBox->AddChildToVerticalBox(GroxNoticeText);
		}
		if (UCanvasPanelSlot* GroxSlot = Root->AddChildToCanvas(GroxPanel))
		{
			GroxSlot->SetAnchors(FAnchors(1.0f, 1.0f));
			GroxSlot->SetAlignment(FVector2D(1.0f, 1.0f));
			GroxSlot->SetPosition(FVector2D(-16.0f, -28.0f));
			GroxSlot->SetAutoSize(true);
		}
	}

	UOverlay* Held = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("HeldStack"));
	HeldIcon = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("HeldIcon"));
	HeldCount = MakeLabel(TEXT(""), FLinearColor::White, 13);
	if (Held && HeldIcon && HeldCount)
	{
		HeldCount->SetFont(AstrosolUi::Font(12, EAstrosolFont::Numbers));
		HeldCount->SetShadowOffset(FVector2D(1.0f, 1.0f));
		HeldCount->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
		// Overlay slots default to the top left corner at the brush's own size.
		if (UOverlaySlot* IconSlot = Held->AddChildToOverlay(HeldIcon))
		{
			IconSlot->SetHorizontalAlignment(HAlign_Fill);
			IconSlot->SetVerticalAlignment(VAlign_Fill);
		}
		if (UOverlaySlot* CountSlot = Held->AddChildToOverlay(HeldCount))
		{
			CountSlot->SetHorizontalAlignment(HAlign_Right);
			CountSlot->SetVerticalAlignment(VAlign_Bottom);
		}
		Held->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* HeldSlot = Root->AddChildToCanvas(Held))
		{
			HeldSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			HeldSlot->SetZOrder(100);
		}
		HeldRoot = Held;
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud held stack"),
			TEXT("UAstrosolHudWidget::BuildHud"),
			TEXT("Failed to create the icon for the stack on the cursor"));
	}

	bBuilt = true;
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

void UAstrosolHudWidget::SetHeldStack(EAstrosolItemId Id, int32 Count, float Size, float Opacity)
{
	if (!HeldRoot || !HeldIcon || !HeldCount)
	{
		return;
	}
	if (Id == EAstrosolItemId::None || Count <= 0)
	{
		HeldRoot->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	if (UTexture2D* Texture = AstrosolLoadItemIcon(Id))
	{
		HeldIcon->SetBrushFromTexture(Texture, false);
		HeldIcon->SetDesiredSizeOverride(FVector2D(Size, Size));
		HeldIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolHud held stack"),
			TEXT("UAstrosolHudWidget::SetHeldStack"),
			FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(Id)));
		HeldIcon->SetVisibility(ESlateVisibility::Hidden);
	}
	HeldCount->SetText(FText::AsNumber(Count));
	HeldRoot->SetRenderOpacity(Opacity);
	HeldRoot->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UCanvasPanelSlot* HeldSlot = Cast<UCanvasPanelSlot>(HeldRoot->Slot))
	{
		HeldSlot->SetSize(FVector2D(Size, Size));
	}
}

void UAstrosolHudWidget::MoveHeldStack(const FVector2D& ScreenPosition)
{
	UCanvasPanelSlot* HeldSlot = HeldRoot ? Cast<UCanvasPanelSlot>(HeldRoot->Slot) : nullptr;
	if (HeldSlot && GetRootWidget())
	{
		HeldSlot->SetPosition(FVector2D(GetRootWidget()->GetCachedGeometry().AbsoluteToLocal(ScreenPosition)));
	}
}

void UAstrosolHudWidget::ApplySunGlare(const FVector2D& SunUV, float Strength, float Aspect, float Look, float Size, float Peak, float RayLength, float Shade)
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
	SunGlareMaterial->SetScalarParameterValue(TEXT("Look"), Look);
	SunGlareMaterial->SetScalarParameterValue(TEXT("Size"), Size);
	SunGlareMaterial->SetScalarParameterValue(TEXT("Peak"), Peak);
	SunGlareMaterial->SetScalarParameterValue(TEXT("RayLength"), RayLength);
	SunGlareMaterial->SetScalarParameterValue(TEXT("Shade"), Shade);
	// The HUD draws above an open inventory, so the glare must not cover the menu.
	const bool bUnderMenu = OwnerCharacter && OwnerCharacter->IsInventoryOpen();
	SunGlareImage->SetVisibility(bUnderMenu ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UAstrosolHudWidget::HideSunGlare()
{
	if (SunGlareMaterial)
	{
		SunGlareMaterial->SetScalarParameterValue(TEXT("Strength"), 0.0f);
		SunGlareMaterial->SetScalarParameterValue(TEXT("Look"), 0.0f);
	}
	if (SunGlareImage)
	{
		SunGlareImage->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UAstrosolHudWidget::SetBuriedBoulderHint(bool bShow, float Uncovered, float UncoveredNeeded)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	if (!BuriedBoulderText)
	{
		return;
	}

	if (!bShow)
	{
		BuriedBoulderText->SetText(FText::GetEmpty());
		BuriedBoulderText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	BuriedBoulderText->SetText(FText::FromString(FString::Printf(
		TEXT("Too buried: %.0f%% uncovered, need %.0f%%"),
		Uncovered * 100.0f,
		UncoveredNeeded * 100.0f)));
	BuriedBoulderText->SetVisibility(ESlateVisibility::HitTestInvisible);
	PlaceBuriedHint();
}

void UAstrosolHudWidget::SetInteractPrompt(const FString& Text)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	if (!InteractPromptText)
	{
		return;
	}
	InteractPromptText->SetText(FText::GetEmpty());
	InteractPromptText->SetVisibility(ESlateVisibility::Collapsed);
	bInteractReady = !Text.IsEmpty();
	const FLinearColor Color = bInteractReady ? AstrosolHud::Interact : FLinearColor(0.82f, 0.86f, 0.80f, 0.90f);
	for (UImage* Bar : CrosshairBars)
	{
		if (Bar)
		{
			Bar->SetColorAndOpacity(Color);
		}
	}
}

void UAstrosolHudWidget::SetGroxNotice(const FString& Text)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	if (!GroxNoticeText)
	{
		return;
	}
	GroxNoticeText->SetText(FText::FromString(Text));
	GroxNoticeText->SetVisibility(Text.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
}

void UAstrosolHudWidget::SetJumpJetGauge(bool bShow, float Stamina, bool bLockedOut, float Hydrogen)
{
	if (!bBuilt)
	{
		BuildHud();
	}

	const float ClampedStamina = FMath::Clamp(Stamina, 0.0f, 1.0f);
	const float ClampedHydrogen = FMath::Clamp(Hydrogen, 0.0f, 100.0f);
	const bool bUnchanged = bJumpJetGaugeShown == bShow
		&& FMath::IsNearlyEqual(JumpJetStamina, ClampedStamina, 0.001f)
		&& bJumpJetLockedOut == bLockedOut
		&& FMath::IsNearlyEqual(JumpJetHydrogen, ClampedHydrogen, 0.05f);
	if (bUnchanged)
	{
		PlaceInteractPrompt();
		return;
	}

	bJumpJetGaugeShown = bShow;
	JumpJetStamina = ClampedStamina;
	bJumpJetLockedOut = bLockedOut;
	JumpJetHydrogen = ClampedHydrogen;
	PlaceInteractPrompt();
	Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UAstrosolHudWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 Layer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	if (bHudHidden || !bJumpJetGaugeShown || CrosshairIsHidden())
	{
		return Layer;
	}

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const FVector2f Center(static_cast<float>(Size.X) * 0.5f, static_cast<float>(Size.Y) * 0.5f);
	const float Radius = AstrosolHud::JumpJetGaugeRadius;
	const float Thickness = AstrosolHud::JumpJetGaugeThickness;

	auto MakeArc = [&](float Share, TArray<FVector2f>& OutPoints)
	{
		OutPoints.Reset();
		const float Clamped = FMath::Clamp(Share, 0.0f, 1.0f);
		if (Clamped <= 0.0f)
		{
			return;
		}
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(AstrosolHud::JumpJetArcSteps * Clamped));
		OutPoints.Reserve(Steps + 1);
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			const float T = Clamped * (static_cast<float>(Index) / static_cast<float>(Steps));
			const float Angle = PI + T * PI;
			OutPoints.Add(FVector2f(
				Center.X + Radius * FMath::Cos(Angle),
				Center.Y - Radius * FMath::Sin(Angle)));
		}
	};

	TArray<FVector2f> Track;
	MakeArc(1.0f, Track);
	if (Track.Num() >= 2)
	{
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			Layer + 1,
			AllottedGeometry.ToPaintGeometry(),
			Track,
			ESlateDrawEffect::None,
			AstrosolHud::JumpJetTrack,
			true,
			Thickness);
	}

	FLinearColor ArcColor = AstrosolHud::JumpJetWhite;
	const float OrangeAt = AstrosolGameConfig::GetFloat(TEXT("jet_gauge_orange"), 0.5f);
	const float RedAt = AstrosolGameConfig::GetFloat(TEXT("jet_gauge_red"), 0.25f);
	if (JumpJetStamina <= RedAt)
	{
		ArcColor = AstrosolHud::JumpJetRed;
	}
	else if (JumpJetStamina <= OrangeAt)
	{
		ArcColor = AstrosolHud::JumpJetOrange;
	}
	if (bJumpJetLockedOut)
	{
		ArcColor.A *= 0.4f;
	}

	TArray<FVector2f> Arc;
	MakeArc(JumpJetStamina, Arc);
	if (Arc.Num() >= 2)
	{
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			Layer + 2,
			AllottedGeometry.ToPaintGeometry(),
			Arc,
			ESlateDrawEffect::None,
			ArcColor,
			true,
			Thickness);
	}

	const float WarnAt = AstrosolGameConfig::GetFloat(TEXT("hydrogen_warn_percent"), 20.0f);
	const float CriticalAt = AstrosolGameConfig::GetFloat(TEXT("hydrogen_critical_percent"), 10.0f);
	if (JumpJetHydrogen <= WarnAt)
	{
		FLinearColor MarkColor = JumpJetHydrogen <= CriticalAt ? AstrosolHud::JumpJetRed : AstrosolHud::JumpJetOrange;
		if (bJumpJetLockedOut)
		{
			MarkColor.A *= 0.7f;
		}
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle("Bold", 12);
		const FString Mark(TEXT("!"));
		FSlateDrawElement::MakeText(
			OutDrawElements,
			Layer + 3,
			AllottedGeometry.ToPaintGeometry(FVector2f(12.0f, 14.0f), FSlateLayoutTransform(FVector2f(Center.X - 4.0f, Center.Y + AstrosolHud::JumpJetMarkY))),
			Mark,
			Font,
			ESlateDrawEffect::None,
			MarkColor);
	}

	return Layer + 3;
}

void UAstrosolHudWidget::SetDebugInfo(const FString& Text)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	if (!DebugInfoText)
	{
		return;
	}
	if (Text.IsEmpty())
	{
		DebugInfoText->SetText(FText::GetEmpty());
		DebugInfoText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	DebugInfoText->SetText(FText::FromString(Text));
	DebugInfoText->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UAstrosolHudWidget::SetHudHidden(bool bHidden)
{
	if (!bBuilt)
	{
		BuildHud();
	}
	bHudHidden = bHidden;
	UPanelWidget* Root = Cast<UPanelWidget>(GetRootWidget());
	if (!Root)
	{
		return;
	}
	const int32 Count = Root->GetChildrenCount();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		UWidget* Child = Root->GetChildAt(Index);
		if (!Child || Child == SunGlareImage)
		{
			continue;
		}
		// Opacity leaves each widget's own show and hide state alone.
		Child->SetRenderOpacity(bHidden ? 0.0f : 1.0f);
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

	if (SunGlareImage && Character->IsInventoryOpen())
	{
		SunGlareImage->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (CrosshairRoot)
	{
		const bool bHideCrosshair = CrosshairIsHidden();
		CrosshairRoot->SetVisibility(bHideCrosshair ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		if (bHideCrosshair)
		{
			SetBuriedBoulderHint(false, 0.0f, 0.0f);
			if (WarningIcon)
			{
				WarningIcon->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		PlaceInteractPrompt();
		PlaceWarningIcon();
		PlaceBuriedHint();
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
	}

	if (WarningIcon)
	{
		const bool bHide = CrosshairIsHidden();
		const EAstrosolAlarm Alarm = bHide ? EAstrosolAlarm::None : Limits.WorstAlarm(FAstrosolVitals::Read(*Stats));
		if (Alarm != ShownAlarm || (bHide && WarningIcon->GetVisibility() != ESlateVisibility::Collapsed))
		{
			ShownAlarm = Alarm;
			FLinearColor Color = AstrosolHud::Minor;
			if (Alarm == EAstrosolAlarm::Critical)
			{
				Color = AstrosolHud::Harm;
			}
			else if (Alarm == EAstrosolAlarm::Major)
			{
				Color = AstrosolHud::Caution;
			}
			WarningIcon->SetColorAndOpacity(Color);
			WarningIcon->SetVisibility(Alarm == EAstrosolAlarm::None ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		}
		PlaceWarningIcon();
		PlaceBuriedHint();
	}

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
			HotbarBorders[Index]->SetBrush(AstrosolUi::SlotBrush(bSelected, AstrosolHud::Gold, AstrosolHud::Slot.A));
		}
	}
}
