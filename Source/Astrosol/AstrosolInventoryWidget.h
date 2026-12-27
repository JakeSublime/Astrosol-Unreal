#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolItemSlotWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolInventoryWidget.generated.h"

class AAstrosolCharacter;
class UBorder;
class UButton;
class UCanvasPanel;
class UImage;
class USizeBox;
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
class UAstrosolRecipeSelect : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TObjectPtr<UAstrosolInventoryWidget> OwnerWidget;

	int32 RecipeSlot = INDEX_NONE;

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
	int32 GetHoveredBackpackIndex() const;
	void SetHoveredBackpackIndex(int32 Index) { HoveredBackpackIndex = Index; }
	void ClearHoveredBackpackIndex(int32 Index);
	void HandleCraftAction(int32 RecipeSlot, int32 Action);
	void HandleRecipeClick(int32 RecipeSlot);
	void HandleSlotRightClick(EAstrosolSlotKind Kind, int32 Index, const FVector2D& ScreenPosition);
	void HandleSlotLeftClick(EAstrosolSlotKind Kind, int32 Index);
	bool HandleSlotDrop(EAstrosolSlotKind SourceKind, int32 SourceIndex, EAstrosolSlotKind TargetKind, int32 TargetIndex);
	void HideActionMenu();

protected:
	virtual void NativeConstruct() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	UFUNCTION()
	void ShowCrafting();

	UFUNCTION()
	void ShowInventory();

	UFUNCTION()
	void HandleUseAction();

	UFUNCTION()
	void HandleCloseInventory();

private:
	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;

	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY()
	TObjectPtr<UVerticalBox> InventoryPage;

	UPROPERTY()
	TObjectPtr<UVerticalBox> CraftingPage;

	UPROPERTY()
	TObjectPtr<UTextBlock> IntegrityText;

	UPROPERTY()
	TObjectPtr<UTextBlock> CraftStatusText;

	UPROPERTY()
	TObjectPtr<UBorder> ActionMenu;

	UPROPERTY()
	TObjectPtr<UBorder> ItemInfoPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> ItemInfoName;

	UPROPERTY()
	TObjectPtr<UTextBlock> ItemInfoBlurb;

	UPROPERTY()
	TObjectPtr<UBorder> CraftInfoPanel;

	UPROPERTY()
	TObjectPtr<UTextBlock> CraftInfoName;

	UPROPERTY()
	TObjectPtr<UTextBlock> CraftInfoBlurb;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolItemSlotWidget>> BackpackSlots;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolItemSlotWidget>> EquipSlots;

	UPROPERTY()
	TArray<TObjectPtr<UImage>> QueueIcons;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> RecipeCountTexts;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolCraftAction>> CraftActions;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolRecipeSelect>> RecipeSelects;

	UPROPERTY()
	TArray<TObjectPtr<UBorder>> RecipeIconBorders;

	TArray<EAstrosolRecipeId> VisibleRecipes;
	TArray<int32> CraftCounts;
	TArray<int32> LastCraftMax;
	TArray<uint8> CraftCountTouched;

	bool bBuilt = false;
	bool bShowingCrafting = false;
	int32 HoveredBackpackIndex = INDEX_NONE;
	int32 ActionBackpackIndex = INDEX_NONE;
	EAstrosolSlotKind SelectedSlotKind = EAstrosolSlotKind::Backpack;
	int32 SelectedSlotIndex = INDEX_NONE;
	int32 SelectedRecipeSlot = INDEX_NONE;

	void BuildInventory();
	void BuildRecipeGrid(UVerticalBox* Page);
	UButton* MakeTextButton(const FName& Name, const FString& Label);
	UButton* BindCraftButton(const FName& Name, const FString& Label, int32 RecipeSlot, int32 Action);
	void ApplyIcon(UImage* Icon, EAstrosolItemId Id, float IconSize = 68.0f);
	void SetCraftCount(int32 RecipeSlot, int32 NewCount, bool bManual);
	int32 MaxCraftsForSlot(int32 RecipeSlot) const;
	void ShowActionMenu(int32 BackpackIndex, const FVector2D& ScreenPosition);
	void ShowItemInfo(EAstrosolItemId Id);
	void ShowRecipeInfo(int32 RecipeSlot);
	void ClearInfoSelection();
	void RefreshInfoWindows();
	void ApplySelectionHighlights();
	void SetInfoWindowShown(UBorder* Panel, bool bShown);
	USizeBox* AddCanvasInfoWindow(UCanvasPanel* Root, UBorder* Panel, const FName& SizeName);
	UBorder* MakeInfoWindow(
		const FName& PanelName,
		TObjectPtr<UTextBlock>& OutName,
		TObjectPtr<UTextBlock>& OutBlurb);
	EAstrosolItemId ItemIdForSlot(EAstrosolSlotKind Kind, int32 Index) const;
};
