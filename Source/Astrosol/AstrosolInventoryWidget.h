#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemContainer.h"
#include "AstrosolItemSlotWidget.h"
#include "AstrosolItemTypes.h"
#include "AstrosolUi.h"
#include "AstrosolInventoryWidget.generated.h"

class AAstrosolCharacter;
class IInputProcessor;
class UWrapBox;

/** The shared screen. A template from assets/content/UI decides which blocks it builds. */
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
	bool HandleWheel(const FKey& Key, const FVector2D& ScreenPosition);
	bool IsTyping() const;
	void SelectRecipe(EAstrosolRecipeId Id);
	void SelectCraftStation(FName Station);

protected:
	virtual void NativeConstruct() override;

private:
	UFUNCTION()
	void HandleSearchChanged(const FText& Text);

	struct FGrid
	{
		EAstrosolSlotKind Kind = EAstrosolSlotKind::Backpack;
		TArray<UAstrosolItemSlotWidget*> Cells;
		UTextBlock* Count = nullptr;
		UWidget* Clip = nullptr;
	};
	struct FRecipeTile
	{
		EAstrosolRecipeId Id = EAstrosolRecipeId::None;
		FString Category;
		FString Search;
		UWidget* Root = nullptr;
		UAstrosolUiButton* Button = nullptr;
		UWidget* Icon = nullptr;
		UTextBlock* Count = nullptr;
	};
	struct FQueueTile
	{
		EAstrosolRecipeId Shown = EAstrosolRecipeId::None;
		UAstrosolUiButton* Button = nullptr;
		UCanvasPanel* Icon = nullptr;
	};
	struct FIngredient
	{
		EAstrosolItemId Id = EAstrosolItemId::None;
		int32 Need = 0;
		EAstrosolRecipeId Option = EAstrosolRecipeId::None;
		UTextBlock* Name = nullptr;
		UTextBlock* Count = nullptr;
	};

	UPROPERTY()
	TObjectPtr<AAstrosolCharacter> OwnerCharacter;
	UPROPERTY()
	TObjectPtr<UCanvasPanel> RootCanvas;
	UPROPERTY()
	TObjectPtr<UAstrosolUiCustomScreen> CustomScreen;
	UPROPERTY()
	TObjectPtr<UBorder> ActionMenu;

	// Children of RootCanvas, which keeps them alive.
	UWidget* FrameRoot = nullptr;
	UTextBlock* StatusText = nullptr;
	UTextBlock* TierText = nullptr;
	TArray<FGrid> Grids;
	UPROPERTY()
	TArray<TObjectPtr<UScrollBox>> Scrolls;
	TArray<TFunction<void()>> Live;

	UEditableTextBox* SearchField = nullptr;
	UAstrosolUiButton* CraftableToggle = nullptr;
	UAstrosolUiButton* CrafterStationButton = nullptr;
	UAstrosolUiButton* RetortStationButton = nullptr;
	UHorizontalBox* TabRow = nullptr;
	UWrapBox* RecipeWrap = nullptr;
	UScrollBox* RecipeScroll = nullptr;
	UTextBlock* NoRecipes = nullptr;
	TArray<TPair<FString, UAstrosolUiButton*>> Tabs;
	TArray<FRecipeTile> Tiles;
	TArray<FQueueTile> QueueTiles;
	UTextBlock* QueueCount = nullptr;
	UTextBlock* QueueStatus = nullptr;
	UProgressBar* QueueBar = nullptr;

	UVerticalBox* Details = nullptr;
	TArray<FIngredient> Ingredients;
	UTextBlock* AmountText = nullptr;
	UTextBlock* HeldCountText = nullptr;
	UAstrosolUiButton* CraftButton = nullptr;
	UAstrosolUiButton* UseButton = nullptr;

	TSharedPtr<IInputProcessor> Listener;
	FAstrosolInventorySettings Settings;
	FAstrosolUiKit Kit;
	FAstrosolUiScreen Screen;
	bool bTransfer = false;
	bool bQuickHeld = false;
	bool bCraftableOnly = false;
	bool bTierSubtitle = false;
	EAstrosolCraftTier BuiltTier = EAstrosolCraftTier::Survival;
	FName BuiltStation;
	FString Search;
	FString Category;
	EAstrosolRecipeId SelectedRecipe = EAstrosolRecipeId::None;
	EAstrosolItemId PinnedItem = EAstrosolItemId::None;
	EAstrosolItemId ShownItem = EAstrosolItemId::None;
	EAstrosolRecipeId ShownRecipe = EAstrosolRecipeId::None;
	bool bDetailsBuilt = false;
	int32 CraftAmount = 1;
	/** True once the player clicked one option of a grouped recipe. */
	bool bOptionChosen = false;
	EAstrosolSlotKind HoverKind = EAstrosolSlotKind::Backpack;
	int32 HoverIndex = INDEX_NONE;
	EAstrosolStackSide ActionSide = EAstrosolStackSide::Backpack;
	int32 ActionIndex = INDEX_NONE;
	EAstrosolStackSide PinnedSide = EAstrosolStackSide::Backpack;
	int32 PinnedIndex = INDEX_NONE;

	UAstrosolInventoryComponent* GetInventory() const;
	void BuildScreen();
	UWidget* BuildColumn(const TArray<FAstrosolUiBlock>& Blocks, float DefaultWidth);
	UWidget* BuildBlock(const FAstrosolUiBlock& Block, float Width);
	float BlockWidth(const FAstrosolUiBlock& Block) const;
	UAstrosolItemSlotWidget* MakeCell(EAstrosolSlotKind Kind, int32 Index, const FString& Ghost = FString());
	UWidget* BuildGrid(const FAstrosolUiBlock& Block);
	UWidget* BuildEquipment(const FAstrosolUiBlock& Block);
	UWidget* BuildTransfer();
	UWidget* BuildRecipes(const FAstrosolUiBlock& Block, float Width);
	UWidget* BuildQueue(const FAstrosolUiBlock& Block, float Width);
	UWidget* BuildLive(const FAstrosolUiBlock& Block);
	UWidget* BuildTabs(const FAstrosolUiBlock& Block, float Width);
	void FillRecipes();
	void RefreshRecipes();
	void RefreshQueue();
	void RefreshDetails();
	void BuildItemDetails(EAstrosolItemId Id);
	void BuildRecipeDetails(EAstrosolRecipeId Id);
	EAstrosolRecipeId AutoOption(EAstrosolRecipeId Id) const;
	void ChooseOption(EAstrosolRecipeId Id);
	void ChangeAmount(int32 Delta);
	void CraftSelected();
	void LeaveSearch();
	FString HintText() const;

	EAstrosolItemId ItemIdForSlot(EAstrosolSlotKind Kind, int32 Index) const;
	void ShowActionMenu(EAstrosolStackSide Side, int32 Index, const FVector2D& ScreenPosition);
	void HideActionMenu();
	bool IsListening() const;
	bool IsQuickDown(const FModifierKeysState& Modifiers) const;
	UAstrosolItemSlotWidget* FindSlotAt(const FVector2D& ScreenPosition) const;
	bool HandleStackKey(const FKey& Key, const FVector2D& ScreenPosition, bool bQuick);
	void HandleSlotKey(const FKey& Key, EAstrosolSlotKind Kind, int32 Index, const FVector2D& ScreenPosition, bool bQuick);
	void AfterStackChange(EAstrosolStackResult Result, EAstrosolStackSide Target);
	void RefreshHeld();
	void MoveAll(EAstrosolStackSide From);
};
