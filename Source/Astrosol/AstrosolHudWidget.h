#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolWristDisplay.h"
#include "AstrosolHudWidget.generated.h"

class AAstrosolCharacter;
class UBorder;
class UImage;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTextBlock;
class UTexture2D;
class UWidget;

UCLASS()
class ASTROSOL_API UAstrosolHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetOwnerCharacter(AAstrosolCharacter* InCharacter);
	void RefreshHud();
	void ApplySunGlare(const FVector2D& SunUV, float Strength, float Aspect, float Look, float Size, float Peak, float RayLength, float Shade);
	void HideSunGlare();
	void SetBuriedBoulderHint(bool bShow, float Uncovered, float UncoveredNeeded);
	/** Non-empty text turns the crosshair cyan. The letter prompt is not drawn. */
	void SetInteractPrompt(const FString& Text);
	/** One Grox line under the boot text. Empty text hides it. */
	void SetGroxNotice(const FString& Text);
	/** Jump jet gauge under the crosshair. Stamina is 0 to 1 and Hydrogen is 0 to 100. */
	void SetJumpJetGauge(bool bShow, float Stamina, bool bLockedOut, float Hydrogen);
	int32 HotbarIndexAtScreenPosition(const FVector2D& ScreenPosition) const;
	/** The stack on the cursor. It draws here so it stays above the hotbar. */
	void SetHeldStack(EAstrosolItemId Id, int32 Count, float Size, float Opacity);
	void MoveHeldStack(const FVector2D& ScreenPosition);
	/** Debug text under the FPS counter. Empty text hides it. */
	void SetDebugInfo(const FString& Text);
	/** Hides the HUD for screenshots. Sun glare stays. */
	void SetHudHidden(bool bHidden);

protected:
	virtual void NativeConstruct() override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;

	UPROPERTY()
	TObjectPtr<UTextBlock> FpsText;

	UPROPERTY()
	TObjectPtr<UTextBlock> VersionText;

	UPROPERTY()
	TObjectPtr<UTextBlock> DebugInfoText;

	bool bHudHidden = false;

	UPROPERTY()
	TObjectPtr<UTexture2D> VignetteTexture;

	UPROPERTY()
	TObjectPtr<UImage> SunGlareImage;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SunGlareMaterial;

	bool bLoggedMissingGlareMaterial = false;

	UPROPERTY()
	TObjectPtr<UWidget> CrosshairRoot;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> CrosshairBars;

	bool bInteractReady = false;

	UPROPERTY()
	TObjectPtr<UTextBlock> GroxNoticeText;

	UPROPERTY()
	TObjectPtr<UTextBlock> BuriedBoulderText;

	UPROPERTY()
	TObjectPtr<UTextBlock> InteractPromptText;

	UPROPERTY()
	TObjectPtr<UImage> WarningIcon;

	UPROPERTY()
	TObjectPtr<UTexture2D> WarningTexture;

	UPROPERTY()
	TArray<TObjectPtr<UBorder>> HotbarBorders;

	UPROPERTY()
	TArray<TObjectPtr<UWidget>> HotbarHitTargets;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> HotbarIcons;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> HotbarCounts;

	UPROPERTY()
	TObjectPtr<UWidget> HeldRoot;

	UPROPERTY()
	TObjectPtr<UImage> HeldIcon;

	UPROPERTY()
	TObjectPtr<UTextBlock> HeldCount;

	bool bBuilt = false;
	FAstrosolVitalLimits Limits;
	EAstrosolAlarm ShownAlarm = EAstrosolAlarm::None;

	bool bJumpJetGaugeShown = false;
	float JumpJetStamina = 1.0f;
	bool bJumpJetLockedOut = false;
	float JumpJetHydrogen = 100.0f;

	void BuildHud();
	UTextBlock* MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size);
	void PlaceInteractPrompt();
	void PlaceBuriedHint();
	void PlaceWarningIcon();
	bool CrosshairIsHidden() const;
};
