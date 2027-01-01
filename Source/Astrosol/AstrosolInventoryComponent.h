#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AstrosolDevFlags.h"
#include "AstrosolItemTypes.h"
#include "AstrosolInventoryComponent.generated.h"

class AAstrosolMachine;
class UAstrosolContainerComponent;
class UAstrosolSurvivalComponent;

/** Where a stack on the inventory screen sits. */
enum class EAstrosolStackSide : uint8
{
	Backpack,
	Container,
	Converter
};

enum class EAstrosolStackResult : uint8
{
	Done,
	Nothing,
	Full
};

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
	const TArray<FAstrosolCraftJob>& GetCraftQueue() const;
	const TArray<FAstrosolCraftJob>& GetSuitCraftQueue() const { return CraftQueue; }
	int32 GetSelectedHotbar() const { return SelectedHotbar; }
	FString GetCraftStatus() const;
	/** The suit crafter is Survival. A placed machine uses its own tier. The cheat menu can raise either. */
	EAstrosolCraftTier GetCrafterTier() const;
	FName GetCraftStation() const;
	void SetCraftStation(FName Station);
	/** Empties the backpack and its hotbar shortcuts. Equipment stays. */
	void ClearBackpack();
	int32 GetMaxCrafts(EAstrosolRecipeId RecipeId) const;
	/** One entry per craft the backpack and free queue slots allow, using First and then the other options of its group. */
	TArray<EAstrosolRecipeId> PlanGroupCrafts(EAstrosolRecipeId First, bool bOnlyFirst = false) const;

	void SetSelectedHotbar(int32 Index);
	bool AddItem(EAstrosolItemId Id, int32 Count);
	bool CanAddItem(EAstrosolItemId Id, int32 Count) const;
	int32 CountItem(EAstrosolItemId Id) const;
	bool RemoveItem(EAstrosolItemId Id, int32 Count);
	bool UseSelectedHotbar();
	bool UseBackpackItem(int32 BackpackIndex);
	bool QueueRecipe(EAstrosolRecipeId RecipeId, int32 Count);
	/** Drops a queued job that has not started. Its ingredients were never taken. */
	bool CancelQueuedJob(int32 Index);
	/** 0 to 1 through the running job. */
	float GetCraftProgress() const;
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

	/** Moves the starting supplies out of the backpack. Anything that does not fit stays. */
	void StowStartingSupplies(UAstrosolContainerComponent* Container);

	// The stack held on the cursor while the inventory screen is open.
	void OpenContainer(UAstrosolContainerComponent* Container);
	/** Returns the held stack and lets go of the open container. */
	void CloseContainer();
	UAstrosolContainerComponent* GetOpenContainer() const;
	void OpenMachine(AAstrosolMachine* Machine);
	void CloseMachine();
	AAstrosolMachine* GetOpenMachine() const;
	FAstrosolItemStack GetStack(EAstrosolStackSide Side, int32 Index) const;
	/** Replaces the backpack, hotbar, equipment, and suit craft queue from a save. */
	void RestoreSave(
		const TArray<FAstrosolItemStack>& InBackpack,
		const TArray<FName>& InHotbar,
		FName InSuit,
		FName InConverter,
		const TArray<FName>& InUpgrades,
		const TArray<FName>& InRecipeKeys,
		const TArray<float>& InRemaining,
		const TArray<uint8>& InStarted,
		int32 InSelectedHotbar);
	const FAstrosolItemStack& GetHeld() const { return Held; }
	bool IsHolding() const { return !Held.IsEmpty(); }
	bool PickUp(EAstrosolStackSide Side, int32 Index, int32 Count);
	EAstrosolStackResult PlaceHeld(EAstrosolStackSide Side, int32 Index, int32 Count, bool bAllowSwap);
	void ReturnHeld();
	EAstrosolStackResult QuickMove(EAstrosolStackSide From, int32 Index);
	/** Returns how many stacks did not fit. */
	int32 MoveAllStacks(EAstrosolStackSide From);
	bool AssignHeldToHotbar(int32 HotbarIndex, bool bReturn);
	bool CanUseStack(EAstrosolStackSide Side, int32 Index) const;
	bool UseStack(EAstrosolStackSide Side, int32 Index);

private:
	UPROPERTY()
	FAstrosolItemStack Held;

	TWeakObjectPtr<UAstrosolContainerComponent> OpenedContainer;
	TWeakObjectPtr<AAstrosolMachine> OpenedMachine;
	EAstrosolStackSide HeldSide = EAstrosolStackSide::Backpack;
	int32 HeldIndex = INDEX_NONE;
	TArray<FAstrosolItemStack> StartingSupplies;

	TArray<FAstrosolItemStack>* SlotsFor(EAstrosolStackSide Side);
	void TidyHotbar();

	UPROPERTY()
	TArray<FAstrosolItemStack> Backpack;

	TArray<EAstrosolItemId> Hotbar;

	EAstrosolItemId SuitSlot = EAstrosolItemId::None;

	EAstrosolItemId ConverterSlot = EAstrosolItemId::None;

	TArray<EAstrosolItemId> UpgradeSlots;

	UPROPERTY()
	TArray<FAstrosolCraftJob> CraftQueue;

	UPROPERTY()
	int32 SelectedHotbar = 0;

	FName CraftStation = FName(TEXT("suit"));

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
