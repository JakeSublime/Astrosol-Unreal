#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemContainer.h"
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
class UScrollBox;
class UTexture2D;
class UUniformGridPanel;
class IInputProcessor;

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
	void HandleSlotHover(EAstrosolSlotKind Kind, int32 Index);
	void HandleSlotUnhover(EAstrosolSlotKind Kind, int32 Index);
	/** Input is watched while the screen is open, so clicks and keys work over the HUD too. */
	void StartListening();
	void StopListening();
	void ReleaseListener();
	void HandlePointerMove(const FVector2D& ScreenPosition);
	bool HandlePointerDown(const FKey& Key, const FVector2D& ScreenPosition, const FModifierKeysState& Modifiers);
	bool HandleKeyDown(const FKey& Key, bool bRepeat, const FModifierKeysState& Modifiers);
	bool HandleKeyUp(const FKey& Key);
	void HandleCraftAction(int32 RecipeSlot, int32 Action);
	void HandleRecipeClick(int32 RecipeSlot);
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

	UFUNCTION()
	void HandleTakeAll();

	UFUNCTION()
	void HandleStoreAll();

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
	TObjectPtr<UVerticalBox> RecipeHost;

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
	TArray<TObjectPtr<UCanvasPanel>> QueueIcons;
	TArray<EAstrosolRecipeId> QueueShown;

	UPROPERTY()
	TArray<TObjectPtr<UTextBlock>> RecipeCountTexts;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolCraftAction>> CraftActions;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolRecipeSelect>> RecipeSelects;

	UPROPERTY()
	TArray<TObjectPtr<UBorder>> RecipeIconBorders;

	UPROPERTY()
	TObjectPtr<UWidget> CardRoot;

	UPROPERTY()
	TObjectPtr<UWidget> CardClose;

	UPROPERTY()
	TObjectPtr<UWidget> TransferRoot;

	UPROPERTY()
	TObjectPtr<UWidget> TransferBackdrop;

	UPROPERTY()
	TObjectPtr<UWidget> TransferLeft;

	UPROPERTY()
	TObjectPtr<UWidget> TransferRight;

	UPROPERTY()
	TObjectPtr<UWidget> TransferMiddle;

	UPROPERTY()
	TObjectPtr<UTextBlock> TransferTitle;

	UPROPERTY()
	TObjectPtr<UTextBlock> TransferStatus;

	UPROPERTY()
	TObjectPtr<UTextBlock> TransferInfoName;

	UPROPERTY()
	TObjectPtr<UTextBlock> TransferInfoBlurb;

	UPROPERTY()
	TObjectPtr<UScrollBox> ContainerScroll;

	UPROPERTY()
	TObjectPtr<UUniformGridPanel> ContainerGrid;

	UPROPERTY()
	TObjectPtr<USizeBox> ContainerGridSize;

	UPROPERTY()
	TObjectPtr<UTexture2D> ArrowLeft;

	UPROPERTY()
	TObjectPtr<UTexture2D> ArrowRight;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolItemSlotWidget>> TransferBackpackSlots;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolItemSlotWidget>> TransferEquipSlots;

	UPROPERTY()
	TArray<TObjectPtr<UAstrosolItemSlotWidget>> ContainerSlots;

	TSharedPtr<IInputProcessor> Listener;
	FAstrosolInventorySettings Settings;
	bool bTransfer = false;
	bool bQuickHeld = false;
	EAstrosolStackSide ActionSide = EAstrosolStackSide::Backpack;

	TArray<EAstrosolRecipeId> VisibleRecipes;
	TArray<int32> CraftCounts;
	TArray<int32> LastCraftMax;
	TArray<uint8> CraftCountTouched;

	bool bBuilt = false;
	bool bShowingCrafting = false;
	EAstrosolCraftTier BuiltCrafterTier = EAstrosolCraftTier::Survival;
	int32 HoveredBackpackIndex = INDEX_NONE;
	int32 ActionBackpackIndex = INDEX_NONE;
	EAstrosolSlotKind SelectedSlotKind = EAstrosolSlotKind::Backpack;
	int32 SelectedSlotIndex = INDEX_NONE;
	int32 SelectedRecipeSlot = INDEX_NONE;

	void BuildInventory();
	void BuildRecipeGrid(UVerticalBox* Page);
	void RebuildRecipeGridIfNeeded();
	UButton* MakeTextButton(const FName& Name, const FString& Label);
	UButton* BindCraftButton(const FName& Name, const FString& Label, int32 RecipeSlot, int32 Action);
	void ApplyIcon(UImage* Icon, EAstrosolItemId Id, float IconSize = 68.0f);
	/** Fills a square with the icon of every output of a recipe. */
	void FillRecipeIcon(UCanvasPanel* Box, EAstrosolRecipeId RecipeId, float IconSize);
	void SetCraftCount(int32 RecipeSlot, int32 NewCount, bool bManual);
	int32 MaxCraftsForSlot(int32 RecipeSlot) const;
	void ShowActionMenu(EAstrosolStackSide Side, int32 BackpackIndex, const FVector2D& ScreenPosition);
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
	EAstrosolItemId InfoItemId() const;

	UAstrosolInventoryComponent* GetInventory() const;
	bool IsListening() const;
	bool IsQuickDown(const FModifierKeysState& Modifiers) const;
	UAstrosolItemSlotWidget* FindSlotAt(const FVector2D& ScreenPosition) const;
	bool HandleStackKey(const FKey& Key, const FVector2D& ScreenPosition, bool bQuick);
	void HandleSlotKey(const FKey& Key, EAstrosolSlotKind Kind, int32 Index, const FVector2D& ScreenPosition, bool bQuick);
	void AfterStackChange(EAstrosolStackResult Result, EAstrosolStackSide Target);
	void RefreshHeld();
	void MoveAll(EAstrosolStackSide From);
	void SetTransferShown(bool bShown);
	void BuildTransfer();
	void BuildContainerSlots(int32 Count);
	void RefreshTransfer();
	UWidget* MakeTransferButton(bool bTake);
	UTexture2D* MakeArrowTexture(bool bLeft);
	UTextBlock* MakeLabel(const FString& Text, const FLinearColor& Color, int32 Size);
	UBorder* MakeTransferPanel(UVerticalBox* Content);
	FString HintText(bool bForTransfer) const;
};
