#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolItemTypes.h"
#include "AstrosolInventoryComponent.generated.h"

class UAstrosolSurvivalComponent;

/**
 * Backpack, hotbar shortcuts, equipment, and the suit craft queue.
 * Crafting advances on a short timer, not on the frame.
 */
UCLASS(ClassGroup = (Astrosol), meta = (BlueprintSpawnableComponent))
class ASTROSOL_API UAstrosolInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolInventoryComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	const TArray<FAstrosolItemStack>& GetBackpack() const { return Backpack; }
	const TArray<EAstrosolItemId>& GetHotbar() const { return Hotbar; }
	EAstrosolItemId GetSuitSlot() const { return SuitSlot; }
	EAstrosolItemId GetConverterSlot() const { return ConverterSlot; }
	EAstrosolItemId GetUpgradeSlot(int32 Index) const;
	const TArray<FAstrosolCraftJob>& GetCraftQueue() const { return CraftQueue; }
	int32 GetSelectedHotbar() const { return SelectedHotbar; }
	FString GetCraftStatus() const;
	EAstrosolCraftTier GetCrafterTier() const { return EAstrosolCraftTier::Survival; }
	int32 GetMaxCrafts(EAstrosolRecipeId RecipeId) const;

	void SetSelectedHotbar(int32 Index);
	bool AddItem(EAstrosolItemId Id, int32 Count);
	bool CanAddItem(EAstrosolItemId Id, int32 Count) const;
	int32 CountItem(EAstrosolItemId Id) const;
	bool RemoveItem(EAstrosolItemId Id, int32 Count);
	bool UseSelectedHotbar();
	bool UseBackpackItem(int32 BackpackIndex);
	bool QueueRecipe(EAstrosolRecipeId RecipeId, int32 Count);
	void AssignHotbarFromBackpack(int32 BackpackIndex, int32 HotbarIndex);
	void AssignHotbarItem(int32 HotbarIndex, EAstrosolItemId Id);
	void ClearHotbarSlot(int32 HotbarIndex);
	void SwapBackpackSlots(int32 FromIndex, int32 ToIndex);
	bool MoveBackpackSlots(int32 FromIndex, int32 ToIndex);
	bool UnequipConverterToBackpack(int32 BackpackIndex);
	bool EquipConverterFromBackpack(int32 BackpackIndex);
	bool HasConverterEquipped() const;
	EAstrosolItemId GetSelectedHotbarItem() const;
	bool CanUseBackpackItem(int32 BackpackIndex) const;

private:
	UPROPERTY()
	TArray<FAstrosolItemStack> Backpack;

	UPROPERTY()
	TArray<EAstrosolItemId> Hotbar;

	UPROPERTY()
	EAstrosolItemId SuitSlot = EAstrosolItemId::None;

	UPROPERTY()
	EAstrosolItemId ConverterSlot = EAstrosolItemId::None;

	UPROPERTY()
	TArray<EAstrosolItemId> UpgradeSlots;

	UPROPERTY()
	TArray<FAstrosolCraftJob> CraftQueue;

	UPROPERTY()
	int32 SelectedHotbar = 0;

	FTimerHandle CraftTimer;

	void GiveStartingKit();
	void StepCrafting();
	bool TryStartJob(FAstrosolCraftJob& Job);
	bool TryFinishJob(FAstrosolCraftJob& Job);
	bool CanFitOutputs(const struct FAstrosolCraftRecipe& Recipe) const;
	bool HasRecipeInputs(const struct FAstrosolCraftRecipe& Recipe) const;
	bool ConsumeRecipeInputs(const struct FAstrosolCraftRecipe& Recipe);
	int32 CountAffordableCrafts(const struct FAstrosolCraftRecipe& Recipe) const;
	bool ApplyConsumable(EAstrosolItemId Id);
	void ClearHotbarIfGone(EAstrosolItemId Id);
	UAstrosolSurvivalComponent* Survival() const;
};
