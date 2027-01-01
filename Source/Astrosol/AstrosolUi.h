#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Dom/JsonObject.h"
#include "Fonts/SlateFontInfo.h"
#include "Layout/Margin.h"
#include "Styling/SlateBrush.h"
#include "AstrosolItemTypes.h"
#include "AstrosolUi.generated.h"

class AAstrosolCharacter;
class UBorder;
class UCanvasPanel;
class UEditableTextBox;
class UHorizontalBox;
class UHorizontalBoxSlot;
class UImage;
class UOverlay;
class UOverlaySlot;
class UProgressBar;
class UScrollBox;
class USizeBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;
class UVerticalBoxSlot;
class UWidgetTree;

/** The shared look, read from Config/ui.cfg. */
struct FAstrosolUiTheme
{
	FLinearColor Panel, Raised, Slot, Line, Text, Muted, Accent, Warning, Danger;
	float TitleSize = 18, HeadingSize = 12, BodySize = 12, SmallSize = 10, NumberSize = 10;
	float SlotSize = 72, SlotGap = 6, IconShare = 0.8f;
	float Padding = 20, ColumnGap = 24, Corner = 3;
	float DetailsWidth = 340, BodyHeight = 600, BottomReserve = 130;
	float PanelOpacity = 0.94f, HudOpacity = 0.78f, GroxOpacity = 0.4f, BackdropOpacity = 0.35f;
	float Blur = 6, FadeSeconds = 0.14f, HoverSeconds = 0.1f;

	float IconSize() const { return FMath::RoundToFloat(SlotSize * IconShare); }
	float GridWidth(int32 Columns) const { return Columns * SlotSize + FMath::Max(Columns - 1, 0) * SlotGap; }
};

enum class EAstrosolFont : uint8 { Regular, Medium, Bold, Numbers };
enum class EAstrosolButtonLook : uint8 { Normal, Primary, Quiet, Selected, Tile, TileSelected };

/** One building block named in a UI JSON file. */
struct FAstrosolUiBlock
{
	FString Type;
	FString Label;
	FString Bind;
	FString Action;
	FString Unit;
	FString Region;
	int32 Columns = 0;
	int32 MaxRows = 0;
	float Width = 0.0f;
	float Max = 100.0f;
	TArray<FAstrosolUiBlock> Children;
};

/** A template from assets/content/UI with one object's changes applied. */
struct FAstrosolUiScreen
{
	FString Template;
	FString Title;
	FString Subtitle;
	FString CustomWidget;
	bool bCustom = false;
	FLinearColor Accent = FLinearColor::White;
	TArray<FAstrosolUiBlock> Left;
	TArray<FAstrosolUiBlock> Middle;
	TArray<FAstrosolUiBlock> Right;
};

/** Button that never takes keyboard focus and runs a plain callback. */
UCLASS()
class ASTROSOL_API UAstrosolUiButton : public UButton
{
	GENERATED_BODY()

public:
	UAstrosolUiButton(const FObjectInitializer& ObjectInitializer);
	TFunction<void()> OnPress;
	void SetLook(EAstrosolButtonLook InLook, const FLinearColor& InAccent);
	UTextBlock* GetLabel() const { return Label; }
	void SetLabel(UTextBlock* InLabel) { Label = InLabel; }
	/** Soft layer that fades in under the cursor. */
	void SetGlow(UWidget* InGlow) { Glow = InGlow; }

private:
	UFUNCTION()
	void HandlePress();
	UFUNCTION()
	void HandleHover();
	UFUNCTION()
	void HandleLeave();
	void Apply();

	UPROPERTY()
	TObjectPtr<UTextBlock> Label;
	UPROPERTY()
	TObjectPtr<UWidget> Glow;
	EAstrosolButtonLook Look = EAstrosolButtonLook::Normal;
	FLinearColor Accent = FLinearColor::White;
	bool bStyled = false;
	bool bOver = false;
};

/**
 * Base for a fully custom screen named by "widget" when "use_shared" is false.
 * The game opens and closes it like any other screen.
 */
UCLASS(Abstract, Blueprintable)
class ASTROSOL_API UAstrosolUiCustomScreen : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, Category = "Astrosol UI")
	void ScreenOpened(AAstrosolCharacter* Player, UObject* Owner);
	virtual void ScreenOpened_Implementation(AAstrosolCharacter* Player, UObject* Owner) {}

	UFUNCTION(BlueprintNativeEvent, Category = "Astrosol UI")
	void ScreenClosed();
	virtual void ScreenClosed_Implementation() {}

	UFUNCTION(BlueprintCallable, Category = "Astrosol UI")
	void CloseScreen();
};

/** Live values and actions that JSON blocks bind to. */
namespace AstrosolUiData
{
	void RegisterValue(const FString& Name, TFunction<float(AAstrosolCharacter&)> Read);
	void RegisterText(const FString& Name, TFunction<FString(AAstrosolCharacter&)> Read);
	void RegisterAction(const FString& Name, TFunction<void(AAstrosolCharacter&)> Run);
	bool Read(const FString& Name, AAstrosolCharacter* Player, float& Out);
	bool ReadText(const FString& Name, AAstrosolCharacter* Player, FString& Out);
	bool Run(const FString& Name, AAstrosolCharacter* Player);
	bool HasValue(const FString& Name);
	bool HasText(const FString& Name);
	bool HasAction(const FString& Name);
}

namespace AstrosolUi
{
	const FAstrosolUiTheme& Theme();
	void ReloadTheme();
	bool ParseColor(const FString& Text, FLinearColor& Out);
	FLinearColor Alpha(FLinearColor Color, float A);
	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T);

	FSlateFontInfo Font(float Size, EAstrosolFont Face = EAstrosolFont::Regular, int32 Spacing = 0);
	FSlateBrush Box(const FLinearColor& Fill, const FLinearColor& Edge = FLinearColor::Transparent, float EdgeWidth = 0.0f, float Radius = -1.0f);
	FSlateBrush PanelBrush(float Opacity);
	FSlateBrush SlotBrush(bool bSelected, const FLinearColor& Accent, float Opacity = 1.0f);
	void StyleField(UEditableTextBox* Field, float Size, const FLinearColor& Accent);
	void StyleScroll(UScrollBox* Scroll);
	UTexture2D* Icon(const FString& Name);
	void SetItemIcon(UImage* Image, EAstrosolItemId Id, float Size);
	void FillRecipeIcon(UWidgetTree* Tree, UCanvasPanel* Canvas, EAstrosolRecipeId RecipeId, float Size);
	void Click(const UObject* Context);
	/** Eases opacity over Seconds. Runs per frame only while it plays. */
	void Fade(UWidget* Widget, float To, float Seconds);
	FString TierName(EAstrosolCraftTier Tier);

	// Content.
	void ResetScreens();
	void AddTemplate(const FString& Id, const TSharedPtr<FJsonObject>& Json);
	void AddObjectUi(FName OwnerKey, const TSharedPtr<FJsonObject>& Json);
	bool HasObjectUi(FName OwnerKey);
	/** The object's own screen, or FallbackTemplate when it names none. */
	FAstrosolUiScreen Resolve(FName OwnerKey, const FString& FallbackTemplate);
}

/** Builds styled widgets in one widget tree. */
struct FAstrosolUiKit
{
	UWidgetTree* Tree = nullptr;
	FLinearColor Accent = FLinearColor::White;

	FAstrosolUiKit() = default;
	FAstrosolUiKit(UWidgetTree* InTree, const FLinearColor& InAccent) : Tree(InTree), Accent(InAccent) {}

	template <typename T> T* Make() const;
	UTextBlock* Text(const FString& Value, float Size, const FLinearColor& Color, EAstrosolFont Face = EAstrosolFont::Regular) const;
	UTextBlock* Heading(const FString& Value) const;
	UTextBlock* Body(const FString& Value) const;
	UTextBlock* Note(const FString& Value) const;
	UTextBlock* Number(const FString& Value) const;
	UBorder* Panel(UWidget* Content, const FSlateBrush& Brush, const FMargin& Pad) const;
	/** The outer frame of a screen, with blur behind it. */
	UWidget* Frame(UWidget* Content, const FMargin& Pad) const;
	USizeBox* Sized(UWidget* Content, float Width, float Height = 0.0f) const;
	UWidget* Divider(bool bVertical = false) const;
	UImage* Glyph(const FString& Name, float Size, const FLinearColor& Color) const;
	UWidget* ItemIcon(EAstrosolItemId Id, float Size) const;
	UAstrosolUiButton* Button(const FString& Label, EAstrosolButtonLook Look, TFunction<void()> OnPress, const FString& GlyphName = FString()) const;
	UAstrosolUiButton* Tile(UWidget* Content, TFunction<void()> OnPress, const FMargin& Pad = FMargin(0.0f)) const;
	UProgressBar* Bar(const FLinearColor& Fill) const;
	UScrollBox* Scroll(UWidget* Content) const;
	/** Heading on the left and a value on the right. */
	UHorizontalBox* HeaderRow(const FString& Title, UTextBlock*& OutValue) const;
};

template <typename T> T* FAstrosolUiKit::Make() const { return Tree->ConstructWidget<T>(T::StaticClass()); }

namespace AstrosolUi
{
	UVerticalBoxSlot* Add(UVerticalBox* Box, UWidget* Child, const FMargin& Pad = FMargin(0.0f), bool bFill = false, EHorizontalAlignment Align = HAlign_Fill);
	UHorizontalBoxSlot* Add(UHorizontalBox* Box, UWidget* Child, const FMargin& Pad = FMargin(0.0f), bool bFill = false, EVerticalAlignment Align = VAlign_Center);
	UOverlaySlot* Layer(UOverlay* Box, UWidget* Child, EHorizontalAlignment H = HAlign_Fill, EVerticalAlignment V = VAlign_Fill, const FMargin& Pad = FMargin(0.0f));
	void SetText(UTextBlock* Label, const FString& Value);
	void Show(UWidget* Widget, bool bShown, ESlateVisibility Shown = ESlateVisibility::SelfHitTestInvisible);
}
