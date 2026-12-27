#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolDevFlags.h"
#include "AstrosolCheatWidget.generated.h"

class AAstrosolCharacter;
class UAstrosolCheatWidget;
class UButton;
class UCheckBox;
class UEditableTextBox;
class UTextBlock;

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

/**
 * Cheat menu: instant craft, all-stat buttons, and one row per survival stat.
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

	bool bBuilt = false;

	void BuildCheatMenu();
	UTextBlock* MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size);
	UButton* MakeTextButton(const FName& Name, const FString& Label, TObjectPtr<UTextBlock>* OutLabel = nullptr);
	UCheckBox* MakePauseCheck(const FName& Name);
	UEditableTextBox* MakeStatField(const FName& Name);
	void StyleField(UEditableTextBox* Field);
	void SyncPauseAllLabel();
	static FString FormatStat(float Value);
	static EAstrosolDevStat StatFromIndex(int32 StatIndex);
};
