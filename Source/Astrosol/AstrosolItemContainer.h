#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "AstrosolItemTypes.h"
#include "AstrosolItemContainer.generated.h"

/** Settings from Config/inventory.cfg and the inventory binds in Config/controls.cfg. */
struct FAstrosolInventorySettings
{
	bool bSuppliesInLocker = true;
	int32 LockerSlots = 30;
	FString LockerName = TEXT("Supply locker");
	FString LockerPrompt = TEXT("Press {key} to open locker");
	float ReachCm = 300.0f;
	float AimMarginCm = 6.0f;
	float CheckSeconds = 0.1f;
	bool bLockerFromSeat = true;

	float SplitFraction = 0.5f;
	bool bSplitRoundsUp = true;
	bool bSplitTakesSingle = true;
	int32 PlaceStep = 1;
	bool bSwapOnPlace = true;
	bool bReturnOnOutsideClick = true;
	bool bUseFromContainer = true;
	bool bClearHotbarOnStore = true;
	bool bCloseOnInteract = true;

	float CellSize = 80.0f;
	float CellGap = 4.0f;
	int32 ContainerColumns = 6;
	int32 ContainerMaxRows = 6;
	float ButtonColumnWidth = 150.0f;
	float InfoStripHeight = 110.0f;
	float BottomReserve = 130.0f;
	float BackdropOpacity = 0.45f;
	float HeldIconSize = 72.0f;
	float HeldOpacity = 0.95f;
	FString TakeAllLabel = TEXT("Take all");
	FString StoreAllLabel = TEXT("Store all");
	FLinearColor Accent = FLinearColor(0.86f, 0.68f, 0.22f, 1.0f);

	FKey InteractKey;
	FKey CloseKey;
	FKey PickKey;
	FKey SplitKey;
	FKey QuickKey;
	FKey MenuKey;
	FKey ClearHotbarKey;

	static FAstrosolInventorySettings Load();
	/** How many items a split takes from a stack of Count. */
	int32 SplitCount(int32 Count) const;
	/** Short readable name of a key, for hints. */
	static FString KeyLabel(const FKey& Key);
};

/**
 * Rules every grid of item stacks follows. A grid holds one stack per item,
 * so adding an item it already has always joins that stack.
 */
namespace AstrosolStacks
{
	FAstrosolItemStack Make(EAstrosolItemId Id, int32 Count);
	int32 Find(const TArray<FAstrosolItemStack>& Slots, EAstrosolItemId Id);
	int32 FindEmpty(const TArray<FAstrosolItemStack>& Slots);
	bool CanAdd(const TArray<FAstrosolItemStack>& Slots, EAstrosolItemId Id);
	/** Joins the existing stack, or fills Preferred when free, or the first free slot. */
	bool Add(TArray<FAstrosolItemStack>& Slots, const FAstrosolItemStack& Stack, int32 Preferred = INDEX_NONE);
	/** Takes up to Count from one slot. */
	FAstrosolItemStack Take(TArray<FAstrosolItemStack>& Slots, int32 Index, int32 Count);
	/** Moves one whole stack. False when the other grid has no room. */
	bool Move(TArray<FAstrosolItemStack>& From, int32 Index, TArray<FAstrosolItemStack>& To);
	/** Moves every stack that fits. Returns how many stacks stayed behind. */
	int32 MoveAll(TArray<FAstrosolItemStack>& From, TArray<FAstrosolItemStack>& To);
}

/** A container in the world that opens beside the backpack. */
UCLASS(ClassGroup = (Astrosol))
class ASTROSOL_API UAstrosolContainerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UAstrosolContainerComponent();

	void Setup(const FString& InTitle, int32 SlotCount);
	const FString& GetTitle() const { return Title; }
	const TArray<FAstrosolItemStack>& GetSlots() const { return Slots; }
	TArray<FAstrosolItemStack>& EditSlots() { return Slots; }

private:
	UPROPERTY()
	TArray<FAstrosolItemStack> Slots;

	FString Title;
};
