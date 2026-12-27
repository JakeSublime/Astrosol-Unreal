#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolInventoryWidget.generated.h"

class AAstrosolCharacter;
class UBorder;
class UButton;
class UImage;
class UTextBlock;
class UVerticalBox;
class UAstrosolInventoryWidget;

UCLASS()
class UAstrosolCraftAction : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAstrosolInventoryWidget> OwnerWidget;

	int32 RecipeSlot = INDEX_NONE;
	int32 Action = 0;

	UFUNCTION()
	void HandleClick();
};

UCLASS()
class ASTROSOL_API UAstrosolInventoryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetOwnerCharacter(AAstrosolCharacter* InCharacter);
	void RefreshInventory();
	int32 GetHoveredBackpackIndex() const { return HoveredBackpackIndex; }
	void HandleCraftAction(int32 RecipeSlot, int32 Action);

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UFUNCTION()
	void ShowCrafting();

	UFUNCTION()
	void ShowInventory();

	UFUNCTION()
	void HandleBackpackHovered();

	UFUNCTION()
	void HandleBackpackUnhovered();

	UFUNCTION()
	void HandleBackpackClicked();

private:
	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;

	UPROPERTY()
	TObjectPtr<UVerticalBox> InventoryPage;

	UPROPERTY()
	TObjectPtr<UVerticalBox> CraftingPage;

	UPROPERTY()
	TObjectPtr<UTextBlock> IntegrityText;

	UPROPERTY()
	TObjectPtr<UTextBlock> CraftStatusText;

	UPROPERTY()
	TArray<TObjectPtr<UButton>> BackpackButtons;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> BackpackIcons;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> BackpackCounts;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> EquipIcons;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> QueueIcons;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> RecipeCountTexts;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolCraftAction>> CraftActions;

	TArray<EAstrosolRecipeId> VisibleRecipes;
	TArray<int32> CraftCounts;
	TArray<int32> LastCraftMax;
	TArray<uint8> CraftCountTouched;

	bool bBuilt = false;
	bool bShowingCrafting = false;
	int32 HoveredBackpackIndex = INDEX_NONE;
	int32 SelectedBackpackIndex = INDEX_NONE;

	void BuildInventory();
	void BuildRecipeGrid(UVerticalBox* Page);
	UButton* MakeTextButton(const FName& Name, const FString& Label);
	UButton* MakeSlotButton(const FName& Name, UImage*& OutIcon, UTextBlock*& OutCount);
	UButton* BindCraftButton(const FName& Name, const FString& Label, int32 RecipeSlot, int32 Action);
	void ApplyIcon(UImage* Icon, EAstrosolItemId Id, float IconSize = 68.0f);
	void SetCraftCount(int32 RecipeSlot, int32 NewCount, bool bManual);
	int32 MaxCraftsForSlot(int32 RecipeSlot) const;
};
