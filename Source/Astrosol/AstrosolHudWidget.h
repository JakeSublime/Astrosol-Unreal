#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolHudWidget.generated.h"

class AAstrosolCharacter;
class UBorder;
class UImage;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProgressBar;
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
	void ApplySunGlare(const FVector2D& SunUV, float Strength, float Aspect);
	void HideSunGlare();

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDragOver(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

private:
	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;

	UPROPERTY()
	TObjectPtr<UTextBlock> FpsText;

	UPROPERTY()
	TObjectPtr<UTextBlock> ClockText;

	UPROPERTY()
	TObjectPtr<UTextBlock> VersionText;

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
	TArray<TObjectPtr<UProgressBar>> StatBars;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> StatValues;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> StatArrows;

	UPROPERTY()
	TObjectPtr<UTextBlock> ExposureText;

	UPROPERTY()
	TObjectPtr<UTextBlock> CoreText;

	UPROPERTY()
	TObjectPtr<UTextBlock> AltText;

	UPROPERTY()
	TObjectPtr<UTextBlock> ExposureArrow;

	UPROPERTY()
	TObjectPtr<UTextBlock> CoreArrow;

	UPROPERTY()
	TObjectPtr<UTextBlock> AltArrow;

	UPROPERTY()
	TArray<TObjectPtr<UBorder>> HotbarBorders;

	UPROPERTY()
	TArray<TObjectPtr<UWidget>> HotbarHitTargets;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> HotbarIcons;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> HotbarCounts;

	bool bBuilt = false;
	bool bHavePrevious = false;
	float PreviousStats[10] = {};

	void BuildHud();
	UTextBlock* MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size);
	void SetArrow(UTextBlock* Arrow, float Current, float Previous, float Deadband);
	int32 HotbarIndexAtScreenPosition(const FVector2D& ScreenPosition) const;
	void RefreshHotbarAssignUi();
};
