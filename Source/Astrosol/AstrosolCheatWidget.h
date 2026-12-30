#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolDevFlags.h"
#include "AstrosolItemTypes.h"
#include "Components/Button.h"
#include "Components/CheckBox.h"
#include "AstrosolCheatWidget.generated.h"

class AAstrosolCharacter;
class UAstrosolCheatWidget;
class UBorder;
class UButton;
class UCheckBox;
class UEditableTextBox;
class UScrollBox;
class USlider;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;

/** One cheat-menu stat row. Binders keep a stable index for UMG click events. */
UCLASS()
class UAstrosolCheatStatBinder : public UObject
{
	GENERATED_BODY()

public:
	int32 StatIndex = 0;
	TWeakObjectPtr<UAstrosolCheatWidget> OwnerWidget;

	UFUNCTION()
	void HandlePauseChanged(bool bIsChecked);

	UFUNCTION()
	void HandleRefill();

	UFUNCTION()
	void HandleEmpty();

	UFUNCTION()
	void HandleTextCommitted(const FText& Text, ETextCommit::Type CommitType);
};

/** Holds a click, check, slider, or text lambda so UMG dynamic events can call it. */
UCLASS()
class UAstrosolCheatBind : public UObject
{
	GENERATED_BODY()

public:
	TFunction<void()> ClickFn;
	TFunction<void(bool)> CheckFn;
	TFunction<void(float)> ValueFn;
	TFunction<void()> CaptureBeginFn;
	TFunction<void()> CaptureEndFn;
	TFunction<void(const FText&)> TextChangedFn;
	TFunction<void(const FText&, ETextCommit::Type)> TextCommitFn;

	UFUNCTION()
	void HandleClick();

	UFUNCTION()
	void HandleCheck(bool bIsChecked);

	UFUNCTION()
	void HandleValue(float Value);

	UFUNCTION()
	void HandleCaptureBegin();

	UFUNCTION()
	void HandleCaptureEnd();

	UFUNCTION()
	void HandleTextChanged(const FText& Text);

	UFUNCTION()
	void HandleTextCommit(const FText& Text, ETextCommit::Type CommitType);
};

/** Mouse-clickable button that does not take keyboard focus. */
UCLASS()
class UAstrosolCheatButton : public UButton
{
	GENERATED_BODY()

public:
	UAstrosolCheatButton(const FObjectInitializer& ObjectInitializer);
};

/** Mouse-clickable checkbox that does not take keyboard focus. */
UCLASS()
class UAstrosolCheatCheckBox : public UCheckBox
{
	GENERATED_BODY()

public:
	UAstrosolCheatCheckBox(const FObjectInitializer& ObjectInitializer);
};

/**
 * Cheat menu: Stats, Player, World, and Debug tabs.
 */
UCLASS()
class ASTROSOL_API UAstrosolCheatWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetOwnerCharacter(AAstrosolCharacter* InCharacter);
	void RefreshCheatMenu();
	void CommitFocusedStat();
	bool HasFocusedStatField() const;

	void ApplyPause(int32 StatIndex, bool bPaused);
	void ApplyRefill(int32 StatIndex);
	void ApplyEmpty(int32 StatIndex);
	void ApplyStatText(int32 StatIndex, const FString& Text);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;

	UFUNCTION()
	void HandleInstantCraftChanged(bool bIsChecked);

	UFUNCTION()
	void HandlePauseAll();

	UFUNCTION()
	void HandleRefillAll();

	UFUNCTION()
	void HandleEmptyAll();

private:
	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;

	UPROPERTY()
	TObjectPtr<UCheckBox> InstantCraftCheck;

	UPROPERTY()
	TObjectPtr<UTextBlock> PauseAllLabel;

	UPROPERTY()
	TArray<TObjectPtr<UEditableTextBox>> StatFields;

	UPROPERTY()
	TArray<TObjectPtr<UCheckBox>> StatPauses;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolCheatStatBinder>> StatBinders;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolCheatBind>> ActionBinds;

	UPROPERTY()
	TObjectPtr<UWidgetSwitcher> TabSwitcher;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> TabLabels;

	UPROPERTY()
	TObjectPtr<UTextBlock> StatusLabel;

	UPROPERTY()
	TObjectPtr<UCheckBox> FlyCheck;

	UPROPERTY()
	TObjectPtr<UCheckBox> NoclipCheck;

	UPROPERTY()
	TObjectPtr<USlider> FlySpeedSlider;

	UPROPERTY()
	TObjectPtr<UTextBlock> FlySpeedLabel;

	UPROPERTY()
	TObjectPtr<UCheckBox> InstantMineCheck;

	UPROPERTY()
	TObjectPtr<UCheckBox> UnlimitedJetCheck;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> CrafterLabels;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> ItemSearchField;

	UPROPERTY()
	TObjectPtr<UScrollBox> ItemListBox;

	UPROPERTY()
	TObjectPtr<UVerticalBox> ItemListInner;

	UPROPERTY()
	TObjectPtr<UTextBlock> SelectedItemLabel;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> GiveAmountField;

	UPROPERTY()
	TObjectPtr<UTextBlock> ClearBackpackLabel;

	UPROPERTY()
	TArray<TObjectPtr<UBorder>> ItemRowBorders;

	UPROPERTY()
	TArray<TObjectPtr<UWidget>> ItemRows;

	TArray<EAstrosolItemId> ItemIds;

	UPROPERTY()
	TObjectPtr<USlider> TimeSlider;

	UPROPERTY()
	TObjectPtr<UTextBlock> ClockLabel;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> SkySpeedLabels;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> TeleportXField;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> TeleportYField;

	UPROPERTY()
	TObjectPtr<UEditableTextBox> TeleportZField;

	UPROPERTY()
	TObjectPtr<UTextBlock> SeedLabel;

	UPROPERTY()
	TObjectPtr<UCheckBox> ChunkGridCheck;

	UPROPERTY()
	TObjectPtr<UCheckBox> InfoCheck;

	UPROPERTY()
	TObjectPtr<UCheckBox> HideHudCheck;

	UPROPERTY()
	TObjectPtr<UCheckBox> HideHelmetCheck;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> GameSpeedLabels;

	bool bBuilt = false;
	bool bFlySliderHeld = false;
	bool bTimeSliderHeld = false;
	bool bClearArmed = false;
	bool bLoggedEmptyItems = false;
	bool bTeleportEdited = false;
	int32 GiveAmount = 10;
	EAstrosolItemId SelectedItemId = EAstrosolItemId::None;

	void BuildCheatMenu();
	void BuildStatsTab(UVerticalBox* Box);
	void BuildPlayerTab(UVerticalBox* Box);
	void BuildWorldTab(UVerticalBox* Box);
	void BuildDebugTab(UVerticalBox* Box);
	void ShowTab(int32 TabIndex);
	void SyncTabLabels();
	void PopulateItemList();
	void FilterItemList();
	void SelectItem(EAstrosolItemId Id);
	void SyncItemSelection();
	void SyncChoiceLabels();
	void SyncClearBackpackLabel();
	void FillTeleportFromPlayer();
	void ApplyGiveAmountText(const FString& Text);
	void ApplyTeleportField(UEditableTextBox* Field);
	UAstrosolCheatBind* MakeBind();
	void BindClick(UButton* Button, TFunction<void()> Fn);
	void BindCheck(UCheckBox* Check, TFunction<void(bool)> Fn);
	void BindSlider(USlider* Slider, TFunction<void(float)> ValueFn, TFunction<void()> BeginFn, TFunction<void()> EndFn);
	void BindText(UEditableTextBox* Field, TFunction<void(const FText&)> ChangedFn, TFunction<void(const FText&, ETextCommit::Type)> CommitFn);
	UTextBlock* MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size);
	UButton* MakeTextButton(const FName& Name, const FString& Label, TObjectPtr<UTextBlock>* OutLabel = nullptr);
	UCheckBox* MakePauseCheck(const FName& Name);
	UEditableTextBox* MakeStatField(const FName& Name);
	USlider* MakeSlider(const FName& Name, float MinValue, float MaxValue, float Step);
	UScrollBox* MakeTabScroll(const FName& Name, UVerticalBox*& OutBox);
	UCheckBox* AddCheckRow(UVerticalBox* Box, const FName& Name, const FString& Label);
	void AddSectionLabel(UVerticalBox* Box, const FString& Text);
	void StyleField(UEditableTextBox* Field);
	void StyleSlider(USlider* Slider);
	void ApplyItemIcon(class UImage* Icon, EAstrosolItemId Id, float IconSize);
	void SyncPauseAllLabel();
	bool FieldIsBusy(const UEditableTextBox* Field) const;
	bool SliderIsBusy(const USlider* Slider, bool bHeld) const;
	class UAstrosolDevToolsComponent* DevTools() const;
	class UAstrosolInventoryComponent* Inventory() const;
	static FString FormatStat(float Value);
	static FString FormatMeters(float Value);
	static EAstrosolDevStat StatFromIndex(int32 StatIndex);
	static bool ParseFloatText(const FString& Text, float& OutValue);
	static bool ParseIntText(const FString& Text, int32& OutValue);
};
