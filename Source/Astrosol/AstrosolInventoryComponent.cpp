#include "AstrosolInventoryComponent.h"

#include "Astrosol.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolDevFlags.h"
#include "AstrosolGameConfig.h"
#include "AstrosolItemContainer.h"
#include "AstrosolMachine.h"
#include "AstrosolSurvivalComponent.h"
#include "GameFramework/Actor.h"

namespace AstrosolInventory
{
	constexpr float StepSeconds = 0.25f;
}

UAstrosolInventoryComponent::UAstrosolInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	Backpack.SetNum(AstrosolItems::BackpackSlots);
	Hotbar.Init(EAstrosolItemId::None, AstrosolItems::HotbarSlots);
	UpgradeSlots.Init(EAstrosolItemId::None, AstrosolItems::UpgradeSlots);
}

void UAstrosolInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	const int32 ConfigBackpack = AstrosolGameConfig::GetInt(TEXT("backpack_slots"), AstrosolItems::BackpackSlots);
	if (ConfigBackpack != AstrosolItems::BackpackSlots)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory backpack slots"),
			TEXT("UAstrosolInventoryComponent::BeginPlay"),
			FString::Printf(TEXT("Config backpack_slots is %d; the inventory card stays at %d"), ConfigBackpack, AstrosolItems::BackpackSlots));
	}
	const int32 ConfigQueue = AstrosolGameConfig::GetInt(TEXT("craft_queue_slots"), AstrosolItems::CraftQueueSlots);
	if (ConfigQueue != AstrosolItems::CraftQueueSlots)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft queue slots"),
			TEXT("UAstrosolInventoryComponent::BeginPlay"),
			FString::Printf(TEXT("Config craft_queue_slots is %d; the crafting card stays at %d"), ConfigQueue, AstrosolItems::CraftQueueSlots));
	}
	GiveStartingKit();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CraftTimer,
			this,
			&UAstrosolInventoryComponent::StepCrafting,
			AstrosolInventory::StepSeconds,
			true);
	}
	else
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory timer"),
			TEXT("UAstrosolInventoryComponent::BeginPlay"),
			TEXT("Inventory component has no world for its craft timer"));
	}
}

void UAstrosolInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CraftTimer);
	}
	Super::EndPlay(EndPlayReason);
}

EAstrosolItemId UAstrosolInventoryComponent::GetUpgradeSlot(int32 Index) const
{
	return UpgradeSlots.IsValidIndex(Index) ? UpgradeSlots[Index] : EAstrosolItemId::None;
}

void UAstrosolInventoryComponent::SetCraftStation(FName Station)
{
	CraftStation = Station.IsNone() ? FName(TEXT("suit")) : Station;
}

EAstrosolCraftTier UAstrosolInventoryComponent::GetCrafterTier() const
{
	const int32 Cheat = FMath::Clamp(AstrosolDevFlags::CrafterTier(), 0, 4);
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return static_cast<EAstrosolCraftTier>(FMath::Clamp(FMath::Max(Machine->GetTier(), Cheat), 0, 4));
	}
	return static_cast<EAstrosolCraftTier>(Cheat);
}

FName UAstrosolInventoryComponent::GetCraftStation() const
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->GetStation();
	}
	return CraftStation;
}

const TArray<FAstrosolCraftJob>& UAstrosolInventoryComponent::GetCraftQueue() const
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->GetCraftQueue();
	}
	return CraftQueue;
}

FString UAstrosolInventoryComponent::GetCraftStatus() const
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->GetCraftStatus();
	}
	if (CraftQueue.Num() == 0)
	{
		return TEXT("Idle");
	}

	const FAstrosolCraftJob& Job = CraftQueue[0];
	if (!Job.bStarted)
	{
		return TEXT("Waiting");
	}

	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId);
	const FString Title = Recipe ? Recipe->Title : FString(AstrosolItems::DisplayName(Job.OutputId));
	return FString::Printf(TEXT("%s  %.1f s"), *Title, Job.RemainingSeconds);
}

int32 UAstrosolInventoryComponent::CountAffordableCrafts(const FAstrosolCraftRecipe& Recipe) const
{
	int32 Affordable = MAX_int32;
	for (int32 Index = 0; Index < Recipe.InputNum; ++Index)
	{
		const FAstrosolCraftAmount& Input = Recipe.Inputs[Index];
		if (Input.Count <= 0)
		{
			continue;
		}
		Affordable = FMath::Min(Affordable, CountItem(Input.Id) / Input.Count);
	}

	return Affordable == MAX_int32 ? 0 : FMath::Max(0, Affordable);
}

int32 UAstrosolInventoryComponent::GetMaxCrafts(EAstrosolRecipeId RecipeId) const
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->GetMaxCrafts(const_cast<UAstrosolInventoryComponent*>(this), RecipeId);
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
	if (!Recipe)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft max"),
			TEXT("UAstrosolInventoryComponent::GetMaxCrafts"),
			TEXT("Craft max asked for a recipe that is not in the list"));
		return 0;
	}

	if (!AstrosolCraft::CrafterCanUse(GetCrafterTier(), Recipe->Tier))
	{
		return 0;
	}

	const int32 FreeSlots = AstrosolItems::CraftQueueSlots - CraftQueue.Num();
	return FMath::Max(0, FMath::Min(CountAffordableCrafts(*Recipe), FreeSlots));
}

TArray<EAstrosolRecipeId> UAstrosolInventoryComponent::PlanGroupCrafts(EAstrosolRecipeId First, bool bOnlyFirst) const
{
	TArray<EAstrosolRecipeId> Plan;
	TArray<EAstrosolRecipeId> Options;
	if (bOnlyFirst)
	{
		Options.Add(First);
	}
	else
	{
		Options = AstrosolCraft::OptionsFor(First, GetCrafterTier(), GetCraftStation());
		Options.Remove(First);
		Options.Insert(First, 0);
	}
	const int32 FreeSlots = AstrosolItems::CraftQueueSlots - GetCraftQueue().Num();
	// Options can share an ingredient, such as water, so each planned craft sets its share aside.
	TMap<EAstrosolItemId, int32> Left;
	for (EAstrosolRecipeId Id : Options)
	{
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Id);
		if (!Recipe || !AstrosolCraft::CrafterCanUse(GetCrafterTier(), Recipe->Tier))
		{
			continue;
		}
		int32 Affordable = CountAffordableCrafts(*Recipe);
		for (const FAstrosolCraftAmount& Input : Recipe->Inputs)
		{
			if (!Left.Contains(Input.Id))
			{
				Left.Add(Input.Id, CountItem(Input.Id));
			}
			if (Input.Count > 0)
			{
				Affordable = FMath::Min(Affordable, Left[Input.Id] / Input.Count);
			}
		}
		Affordable = FMath::Min(Affordable, FreeSlots - Plan.Num());
		if (Affordable <= 0)
		{
			continue;
		}
		for (const FAstrosolCraftAmount& Input : Recipe->Inputs)
		{
			Left[Input.Id] -= Input.Count * Affordable;
		}
		for (int32 Index = 0; Index < Affordable; ++Index)
		{
			Plan.Add(Id);
		}
	}
	return Plan;
}

void UAstrosolInventoryComponent::SetSelectedHotbar(int32 Index)
{
	if (Index >= 0 && Index < AstrosolItems::HotbarSlots)
	{
		SelectedHotbar = Index;
	}
}

bool UAstrosolInventoryComponent::CanAddItem(EAstrosolItemId Id, int32 Count) const
{
	if (Id == EAstrosolItemId::None || Count <= 0)
	{
		return false;
	}
	if (CountItem(Id) > 0)
	{
		return true;
	}
	for (const FAstrosolItemStack& Stack : Backpack)
	{
		if (Stack.IsEmpty())
		{
			return true;
		}
	}
	return false;
}

bool UAstrosolInventoryComponent::AddItem(EAstrosolItemId Id, int32 Count)
{
	if (Id == EAstrosolItemId::None || Count <= 0)
	{
		return false;
	}

	for (FAstrosolItemStack& Stack : Backpack)
	{
		if (Stack.Id == Id)
		{
			Stack.Count += Count;
			if (Stack.Key.IsNone())
			{
				Stack.Key = AstrosolItems::PieceKey(Id);
			}
			return true;
		}
	}

	for (FAstrosolItemStack& Stack : Backpack)
	{
		if (Stack.IsEmpty())
		{
			Stack.Id = Id;
			Stack.Key = AstrosolItems::PieceKey(Id);
			Stack.Count = Count;
			return true;
		}
	}

	AstrosolLogFailure(
		TEXT("AstrosolInventory add"),
		TEXT("UAstrosolInventoryComponent::AddItem"),
		TEXT("Backpack has no free slot for the new item"));
	return false;
}

int32 UAstrosolInventoryComponent::CountItem(EAstrosolItemId Id) const
{
	int32 Total = 0;
	for (const FAstrosolItemStack& Stack : Backpack)
	{
		if (Stack.Id == Id)
		{
			Total += Stack.Count;
		}
	}
	return Total;
}

bool UAstrosolInventoryComponent::RemoveItem(EAstrosolItemId Id, int32 Count)
{
	if (CountItem(Id) < Count)
	{
		return false;
	}

	int32 Remaining = Count;
	for (FAstrosolItemStack& Stack : Backpack)
	{
		if (Stack.Id != Id)
		{
			continue;
		}
		const int32 Take = FMath::Min(Stack.Count, Remaining);
		Stack.Count -= Take;
		Remaining -= Take;
		if (Stack.Count <= 0)
		{
			Stack = FAstrosolItemStack();
		}
		if (Remaining <= 0)
		{
			return true;
		}
	}
	return Remaining <= 0;
}

bool UAstrosolInventoryComponent::ApplyConsumable(EAstrosolItemId Id)
{
	UAstrosolSurvivalComponent* Stats = Survival();
	if (!Stats)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory use"),
			TEXT("UAstrosolInventoryComponent::ApplyConsumable"),
			TEXT("No survival component to receive the consumable"));
		return false;
	}

	const FName UseKind = AstrosolItems::ConsumableUseKind(Id);
	const float Restore = AstrosolItems::ConsumableRestore(Id);
	if (UseKind.IsNone() || Restore <= 0.0f)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory consumable"),
			TEXT("UAstrosolInventoryComponent::ApplyConsumable"),
			FString::Printf(TEXT("Consumable %s has no use kind or restore amount in the content registry"), AstrosolItems::DisplayName(Id)));
		return false;
	}

	if (UseKind == FName(TEXT("oxygen")))
	{
		Stats->RestoreOxygen(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("thirst")))
	{
		Stats->RestoreThirst(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("energy")))
	{
		Stats->RestoreSuitEnergy(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("hunger")))
	{
		Stats->RestoreHunger(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("health")))
	{
		Stats->RestoreHealth(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("hydrogen")))
	{
		Stats->RestoreHydrogen(Restore);
		return true;
	}
	if (UseKind == FName(TEXT("suit_integrity")))
	{
		Stats->RestoreSuitIntegrity(Restore);
		return true;
	}

	AstrosolLogFailure(
		TEXT("AstrosolInventory consumable use"),
		TEXT("UAstrosolInventoryComponent::ApplyConsumable"),
		FString::Printf(TEXT("Unknown consumable use kind %s"), *UseKind.ToString()));
	return false;
}

void UAstrosolInventoryComponent::ClearHotbarIfGone(EAstrosolItemId Id)
{
	if (CountItem(Id) > 0)
	{
		return;
	}
	for (EAstrosolItemId& Slot : Hotbar)
	{
		if (Slot == Id)
		{
			Slot = EAstrosolItemId::None;
		}
	}
}

bool UAstrosolInventoryComponent::UseSelectedHotbar()
{
	if (!Hotbar.IsValidIndex(SelectedHotbar))
	{
		return false;
	}

	const EAstrosolItemId Id = Hotbar[SelectedHotbar];
	if (!AstrosolItems::IsConsumable(Id) || CountItem(Id) <= 0)
	{
		return false;
	}

	if (!RemoveItem(Id, 1) || !ApplyConsumable(Id))
	{
		return false;
	}

	ClearHotbarIfGone(Id);
	return true;
}

bool UAstrosolInventoryComponent::UseBackpackItem(int32 BackpackIndex)
{
	if (!Backpack.IsValidIndex(BackpackIndex) || Backpack[BackpackIndex].IsEmpty())
	{
		return false;
	}

	const EAstrosolItemId Id = Backpack[BackpackIndex].Id;
	if (!AstrosolItems::IsConsumable(Id))
	{
		return false;
	}

	if (!RemoveItem(Id, 1) || !ApplyConsumable(Id))
	{
		return false;
	}

	ClearHotbarIfGone(Id);
	return true;
}

bool UAstrosolInventoryComponent::CancelQueuedJob(int32 Index)
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->CancelQueuedJob(Index);
	}
	if (!CraftQueue.IsValidIndex(Index) || CraftQueue[Index].bStarted)
	{
		return false;
	}
	CraftQueue.RemoveAt(Index);
	return true;
}

float UAstrosolInventoryComponent::GetCraftProgress() const
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->GetCraftProgress();
	}
	if (CraftQueue.Num() == 0 || !CraftQueue[0].bStarted)
	{
		return 0.0f;
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(CraftQueue[0].RecipeId);
	if (!Recipe || Recipe->Seconds <= 0.0f)
	{
		return 1.0f;
	}
	return FMath::Clamp(1.0f - CraftQueue[0].RemainingSeconds / Recipe->Seconds, 0.0f, 1.0f);
}

bool UAstrosolInventoryComponent::QueueRecipe(EAstrosolRecipeId RecipeId, int32 Count)
{
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		return Machine->QueueRecipe(this, RecipeId, Count);
	}
	if (Count <= 0)
	{
		return false;
	}

	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
	if (!Recipe)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft queue"),
			TEXT("UAstrosolInventoryComponent::QueueRecipe"),
			TEXT("Tried to queue a recipe that is not in the list"));
		return false;
	}

	if (!AstrosolCraft::CrafterCanUse(GetCrafterTier(), Recipe->Tier))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft tier"),
			TEXT("UAstrosolInventoryComponent::QueueRecipe"),
			TEXT("Suit crafter cannot use a recipe above its tier"));
		return false;
	}

	if (!AstrosolCraft::StationMatches(*Recipe, GetCraftStation()))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft station"),
			TEXT("UAstrosolInventoryComponent::QueueRecipe"),
			TEXT("Recipe belongs to a different suit station"));
		return false;
	}

	bool bQueued = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (CraftQueue.Num() >= AstrosolItems::CraftQueueSlots)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory craft queue"),
				TEXT("UAstrosolInventoryComponent::QueueRecipe"),
				TEXT("Craft queue is full"));
			break;
		}

		FAstrosolCraftJob Job;
		Job.RecipeId = Recipe->Id;
		Job.OutputId = Recipe->OutputNum > 0 ? Recipe->Outputs[0].Id : Recipe->DisplayId;
		Job.RemainingSeconds = Recipe->Seconds;
		Job.bStarted = false;
		Job.Station = Recipe->Station;
		CraftQueue.Add(Job);
		bQueued = true;
	}
	return bQueued;
}

void UAstrosolInventoryComponent::AssignHotbarFromBackpack(int32 BackpackIndex, int32 HotbarIndex)
{
	if (!Backpack.IsValidIndex(BackpackIndex) || !Hotbar.IsValidIndex(HotbarIndex))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory hotbar assign"),
			TEXT("UAstrosolInventoryComponent::AssignHotbarFromBackpack"),
			FString::Printf(TEXT("Backpack index %d or hotbar index %d is out of range"), BackpackIndex, HotbarIndex));
		return;
	}

	if (Backpack[BackpackIndex].IsEmpty())
	{
		return;
	}

	AssignHotbarItem(HotbarIndex, Backpack[BackpackIndex].Id);
}

void UAstrosolInventoryComponent::AssignHotbarItem(int32 HotbarIndex, EAstrosolItemId Id)
{
	if (!Hotbar.IsValidIndex(HotbarIndex))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory hotbar assign"),
			TEXT("UAstrosolInventoryComponent::AssignHotbarItem"),
			FString::Printf(TEXT("Hotbar index %d is out of range"), HotbarIndex));
		return;
	}
	if (Id != EAstrosolItemId::None && CountItem(Id) <= 0 && ConverterSlot != Id)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory hotbar assign"),
			TEXT("UAstrosolInventoryComponent::AssignHotbarItem"),
			FString::Printf(TEXT("Cannot assign %s because that stack is not held"), AstrosolItems::DisplayName(Id)));
		return;
	}
	if (Id != EAstrosolItemId::None)
	{
		for (int32 Index = 0; Index < Hotbar.Num(); ++Index)
		{
			if (Hotbar[Index] == Id)
			{
				Hotbar[Index] = EAstrosolItemId::None;
			}
		}
	}
	Hotbar[HotbarIndex] = Id;
}

void UAstrosolInventoryComponent::ClearHotbarSlot(int32 HotbarIndex)
{
	if (Hotbar.IsValidIndex(HotbarIndex))
	{
		Hotbar[HotbarIndex] = EAstrosolItemId::None;
	}
}

void UAstrosolInventoryComponent::SwapBackpackSlots(int32 FromIndex, int32 ToIndex)
{
	MoveBackpackSlots(FromIndex, ToIndex);
}

bool UAstrosolInventoryComponent::MoveBackpackSlots(int32 FromIndex, int32 ToIndex)
{
	if (!Backpack.IsValidIndex(FromIndex) || !Backpack.IsValidIndex(ToIndex) || FromIndex == ToIndex)
	{
		return false;
	}

	FAstrosolItemStack& From = Backpack[FromIndex];
	FAstrosolItemStack& To = Backpack[ToIndex];
	if (From.IsEmpty())
	{
		return false;
	}
	if (To.IsEmpty())
	{
		To = From;
		From = FAstrosolItemStack();
		return true;
	}
	if (To.Id == From.Id)
	{
		To.Count += From.Count;
		From = FAstrosolItemStack();
		return true;
	}
	Backpack.Swap(FromIndex, ToIndex);
	return true;
}

bool UAstrosolInventoryComponent::HasConverterEquipped() const
{
	return AstrosolItems::CanEquipInConverterSlot(ConverterSlot);
}

EAstrosolItemId UAstrosolInventoryComponent::GetSelectedHotbarItem() const
{
	if (!Hotbar.IsValidIndex(SelectedHotbar))
	{
		return EAstrosolItemId::None;
	}
	const EAstrosolItemId Id = Hotbar[SelectedHotbar];
	return CountItem(Id) > 0 ? Id : EAstrosolItemId::None;
}

bool UAstrosolInventoryComponent::CanUseBackpackItem(int32 BackpackIndex) const
{
	return Backpack.IsValidIndex(BackpackIndex)
		&& !Backpack[BackpackIndex].IsEmpty()
		&& AstrosolItems::IsConsumable(Backpack[BackpackIndex].Id);
}

bool UAstrosolInventoryComponent::UnequipConverterToBackpack(int32 BackpackIndex)
{
	if (!HasConverterEquipped() || !Backpack.IsValidIndex(BackpackIndex))
	{
		return false;
	}

	const EAstrosolItemId ToolId = ConverterSlot;
	FAstrosolItemStack& Target = Backpack[BackpackIndex];
	if (Target.IsEmpty())
	{
		Target.Id = ToolId;
		Target.Key = AstrosolItems::PieceKey(ToolId);
		Target.Count = 1;
		ConverterSlot = EAstrosolItemId::None;
		return true;
	}
	if (Target.Id == ToolId)
	{
		Target.Count += 1;
		ConverterSlot = EAstrosolItemId::None;
		return true;
	}

	AstrosolLogFailure(
		TEXT("AstrosolInventory unequip converter"),
		TEXT("UAstrosolInventoryComponent::UnequipConverterToBackpack"),
		TEXT("A tool can leave the tool slot only into an empty backpack cell or a stack of that same tool"));
	return false;
}

bool UAstrosolInventoryComponent::EquipConverterFromBackpack(int32 BackpackIndex)
{
	if (!Backpack.IsValidIndex(BackpackIndex) || Backpack[BackpackIndex].IsEmpty())
	{
		return false;
	}
	const EAstrosolItemId Incoming = Backpack[BackpackIndex].Id;
	if (!AstrosolItems::CanEquipInConverterSlot(Incoming))
	{
		return false;
	}

	if (HasConverterEquipped())
	{
		const EAstrosolItemId Previous = ConverterSlot;
		if (Backpack[BackpackIndex].Count > 1)
		{
			Backpack[BackpackIndex].Count -= 1;
			if (!AddItem(Previous, 1))
			{
				Backpack[BackpackIndex].Count += 1;
				AstrosolLogFailure(
					TEXT("AstrosolInventory equip converter"),
					TEXT("UAstrosolInventoryComponent::EquipConverterFromBackpack"),
					TEXT("No room to put the previously equipped tool back in the backpack"));
				return false;
			}
		}
		else
		{
			Backpack[BackpackIndex].Id = Previous;
			Backpack[BackpackIndex].Key = AstrosolItems::PieceKey(Previous);
			Backpack[BackpackIndex].Count = 1;
		}
		ConverterSlot = Incoming;
		return true;
	}

	if (Backpack[BackpackIndex].Count > 1)
	{
		Backpack[BackpackIndex].Count -= 1;
	}
	else
	{
		Backpack[BackpackIndex] = FAstrosolItemStack();
	}
	ConverterSlot = Incoming;
	return true;
}

void UAstrosolInventoryComponent::GiveStartingKit()
{
	SuitSlot = EAstrosolItemId::None;
	ConverterSlot = EAstrosolItemId::None;

	TArray<TPair<FString, FString>> BackpackEntries;
	AstrosolGameConfig::GetSection(TEXT("new_game.cfg"), TEXT("backpack"), BackpackEntries);
	if (BackpackEntries.Num() == 0)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory starting kit"),
			TEXT("UAstrosolInventoryComponent::GiveStartingKit"),
			TEXT("Config/new_game.cfg [backpack] has no entries"));
	}
	for (const TPair<FString, FString>& Entry : BackpackEntries)
	{
		const EAstrosolItemId Id = AstrosolItems::ItemIdFromKey(FName(*Entry.Key));
		const int32 Count = FCString::Atoi(*Entry.Value);
		if (Id == EAstrosolItemId::None)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory starting kit"),
				TEXT("UAstrosolInventoryComponent::GiveStartingKit"),
				FString::Printf(TEXT("Config/new_game.cfg [backpack] names unknown item %s"), *Entry.Key));
			continue;
		}
		if (Count <= 0)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory starting kit"),
				TEXT("UAstrosolInventoryComponent::GiveStartingKit"),
				FString::Printf(TEXT("Config/new_game.cfg [backpack] %s has count %s"), *Entry.Key, *Entry.Value));
			continue;
		}
		AddItem(Id, Count);
	}

	TArray<TPair<FString, FString>> EquipmentEntries;
	AstrosolGameConfig::GetSection(TEXT("new_game.cfg"), TEXT("equipment"), EquipmentEntries);
	for (const TPair<FString, FString>& Entry : EquipmentEntries)
	{
		const EAstrosolItemId Id = AstrosolItems::ItemIdFromKey(FName(*Entry.Value));
		if (Entry.Key.Equals(TEXT("suit"), ESearchCase::IgnoreCase))
		{
			UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
			if (Id == EAstrosolItemId::None || !Content || !Content->CanEquipInSuitSlot(Id))
			{
				AstrosolLogFailure(
					TEXT("AstrosolInventory starting kit"),
					TEXT("UAstrosolInventoryComponent::GiveStartingKit"),
					FString::Printf(TEXT("Config/new_game.cfg [equipment] suit '%s' is not a known suit"), *Entry.Value));
				continue;
			}
			SuitSlot = Id;
		}
		else if (Entry.Key.Equals(TEXT("tool"), ESearchCase::IgnoreCase))
		{
			if (Id == EAstrosolItemId::None || !AstrosolItems::CanEquipInConverterSlot(Id))
			{
				AstrosolLogFailure(
					TEXT("AstrosolInventory starting kit"),
					TEXT("UAstrosolInventoryComponent::GiveStartingKit"),
					FString::Printf(TEXT("Config/new_game.cfg [equipment] tool '%s' is not a known tool"), *Entry.Value));
				continue;
			}
			ConverterSlot = Id;
		}
	}

	StartingSupplies = Backpack.FilterByPredicate([](const FAstrosolItemStack& Stack) { return !Stack.IsEmpty(); });
}

void UAstrosolInventoryComponent::RestoreSave(
	const TArray<FAstrosolItemStack>& InBackpack,
	const TArray<FName>& InHotbar,
	FName InSuit,
	FName InConverter,
	const TArray<FName>& InUpgrades,
	const TArray<FName>& InRecipeKeys,
	const TArray<float>& InRemaining,
	const TArray<uint8>& InStarted,
	int32 InSelectedHotbar)
{
	Held = FAstrosolItemStack();
	HeldIndex = INDEX_NONE;
	Backpack.SetNum(AstrosolItems::BackpackSlots);
	for (int32 Index = 0; Index < Backpack.Num(); ++Index)
	{
		Backpack[Index] = InBackpack.IsValidIndex(Index) ? InBackpack[Index] : FAstrosolItemStack();
	}
	Hotbar.Init(EAstrosolItemId::None, AstrosolItems::HotbarSlots);
	for (int32 Index = 0; Index < Hotbar.Num() && Index < InHotbar.Num(); ++Index)
	{
		Hotbar[Index] = AstrosolItems::ItemIdFromKey(InHotbar[Index]);
	}
	SuitSlot = AstrosolItems::ItemIdFromKey(InSuit);
	ConverterSlot = AstrosolItems::ItemIdFromKey(InConverter);
	UpgradeSlots.Init(EAstrosolItemId::None, AstrosolItems::UpgradeSlots);
	for (int32 Index = 0; Index < UpgradeSlots.Num() && Index < InUpgrades.Num(); ++Index)
	{
		UpgradeSlots[Index] = AstrosolItems::ItemIdFromKey(InUpgrades[Index]);
	}
	CraftQueue.Reset();
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	for (int32 Index = 0; Index < InRecipeKeys.Num(); ++Index)
	{
		const EAstrosolRecipeId RecipeId = Content ? Content->RecipeIdForKey(InRecipeKeys[Index]) : EAstrosolRecipeId::None;
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
		if (!Recipe)
		{
			continue;
		}
		FAstrosolCraftJob Job;
		Job.RecipeId = Recipe->Id;
		Job.OutputId = Recipe->OutputNum > 0 ? Recipe->Outputs[0].Id : Recipe->DisplayId;
		Job.RemainingSeconds = InRemaining.IsValidIndex(Index) ? InRemaining[Index] : Recipe->Seconds;
		Job.bStarted = InStarted.IsValidIndex(Index) && InStarted[Index] != 0;
		Job.Station = Recipe->Station;
		CraftQueue.Add(Job);
	}
	SelectedHotbar = FMath::Clamp(InSelectedHotbar, 0, AstrosolItems::HotbarSlots - 1);
}

void UAstrosolInventoryComponent::ClearBackpack()
{
	if (IsHolding() && HeldSide == EAstrosolStackSide::Backpack)
	{
		Held = FAstrosolItemStack();
		HeldIndex = INDEX_NONE;
	}
	for (FAstrosolItemStack& Stack : Backpack)
	{
		Stack = FAstrosolItemStack();
	}
	for (EAstrosolItemId& Slot : Hotbar)
	{
		Slot = EAstrosolItemId::None;
	}
}

void UAstrosolInventoryComponent::StowStartingSupplies(UAstrosolContainerComponent* Container)
{
	if (!Container)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory stow supplies"),
			TEXT("UAstrosolInventoryComponent::StowStartingSupplies"),
			TEXT("No container was given, so the starting supplies stay in the backpack"));
		return;
	}
	for (const FAstrosolItemStack& Supply : StartingSupplies)
	{
		FAstrosolItemStack Moved = Supply;
		Moved.Count = FMath::Min(Supply.Count, CountItem(Supply.Id));
		if (Moved.Count <= 0)
		{
			continue;
		}
		if (AstrosolStacks::Add(Container->EditSlots(), Moved))
		{
			RemoveItem(Moved.Id, Moved.Count);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory stow supplies"),
				TEXT("UAstrosolInventoryComponent::StowStartingSupplies"),
				FString::Printf(TEXT("%s has no room for %s, so it stays in the backpack"), *Container->GetTitle(), AstrosolItems::DisplayName(Moved.Id)));
		}
	}
	StartingSupplies.Reset();
}

void UAstrosolInventoryComponent::OpenContainer(UAstrosolContainerComponent* Container)
{
	ReturnHeld();
	CloseMachine();
	OpenedContainer = Container;
}

void UAstrosolInventoryComponent::CloseContainer()
{
	ReturnHeld();
	OpenedContainer.Reset();
}

UAstrosolContainerComponent* UAstrosolInventoryComponent::GetOpenContainer() const
{
	return OpenedContainer.Get();
}

void UAstrosolInventoryComponent::OpenMachine(AAstrosolMachine* Machine)
{
	ReturnHeld();
	if (AAstrosolMachine* Previous = OpenedMachine.Get())
	{
		if (Previous != Machine)
		{
			Previous->SetSuitPower(false);
		}
	}
	OpenedContainer.Reset();
	OpenedMachine = Machine;
	if (Machine && Machine->GetFuel() && Machine->GetFuel()->GetSlots().Num() > 0)
	{
		OpenedContainer = Machine->GetFuel();
	}
}

void UAstrosolInventoryComponent::CloseMachine()
{
	ReturnHeld();
	if (AAstrosolMachine* Machine = OpenedMachine.Get())
	{
		Machine->SetSuitPower(false);
	}
	OpenedMachine.Reset();
}

AAstrosolMachine* UAstrosolInventoryComponent::GetOpenMachine() const
{
	return OpenedMachine.Get();
}

TArray<FAstrosolItemStack>* UAstrosolInventoryComponent::SlotsFor(EAstrosolStackSide Side)
{
	if (Side == EAstrosolStackSide::Backpack)
	{
		return &Backpack;
	}
	UAstrosolContainerComponent* Container = OpenedContainer.Get();
	return Side == EAstrosolStackSide::Container && Container ? &Container->EditSlots() : nullptr;
}

FAstrosolItemStack UAstrosolInventoryComponent::GetStack(EAstrosolStackSide Side, int32 Index) const
{
	if (Side == EAstrosolStackSide::Converter)
	{
		FAstrosolItemStack Stack;
		if (ConverterSlot != EAstrosolItemId::None)
		{
			Stack.Id = ConverterSlot;
			Stack.Key = AstrosolItems::PieceKey(ConverterSlot);
			Stack.Count = 1;
		}
		return Stack;
	}
	const UAstrosolContainerComponent* Container = OpenedContainer.Get();
	const TArray<FAstrosolItemStack>* Slots = Side == EAstrosolStackSide::Backpack ? &Backpack : (Container ? &Container->GetSlots() : nullptr);
	return Slots && Slots->IsValidIndex(Index) ? (*Slots)[Index] : FAstrosolItemStack();
}

void UAstrosolInventoryComponent::TidyHotbar()
{
	if (AstrosolGameConfig::GetInt(TEXT("inventory_clear_hotbar_on_store"), 1) == 0)
	{
		return;
	}
	for (EAstrosolItemId& Slot : Hotbar)
	{
		if (Slot == EAstrosolItemId::None || Slot == ConverterSlot || CountItem(Slot) > 0)
		{
			continue;
		}
		if (IsHolding() && Held.Id == Slot && HeldSide != EAstrosolStackSide::Container)
		{
			continue;
		}
		Slot = EAstrosolItemId::None;
	}
}

bool UAstrosolInventoryComponent::PickUp(EAstrosolStackSide Side, int32 Index, int32 Count)
{
	if (IsHolding() || Count <= 0)
	{
		return false;
	}
	if (Side == EAstrosolStackSide::Converter)
	{
		if (!HasConverterEquipped())
		{
			return false;
		}
		Held = AstrosolStacks::Make(ConverterSlot, 1);
		ConverterSlot = EAstrosolItemId::None;
	}
	else if (TArray<FAstrosolItemStack>* Slots = SlotsFor(Side))
	{
		Held = AstrosolStacks::Take(*Slots, Index, Count);
	}
	HeldSide = Side;
	HeldIndex = Index;
	return IsHolding();
}

EAstrosolStackResult UAstrosolInventoryComponent::PlaceHeld(EAstrosolStackSide Side, int32 Index, int32 Count, bool bAllowSwap)
{
	if (!IsHolding() || Count <= 0)
	{
		return EAstrosolStackResult::Nothing;
	}

	if (Side == EAstrosolStackSide::Converter)
	{
		if (!AstrosolItems::CanEquipInConverterSlot(Held.Id) || ConverterSlot != EAstrosolItemId::None)
		{
			return EAstrosolStackResult::Nothing;
		}
		ConverterSlot = Held.Id;
		Count = 1;
	}
	else
	{
		TArray<FAstrosolItemStack>* Slots = SlotsFor(Side);
		if (!Slots || !Slots->IsValidIndex(Index))
		{
			return EAstrosolStackResult::Nothing;
		}
		if (Side == EAstrosolStackSide::Container)
		{
			if (UAstrosolContainerComponent* Container = OpenedContainer.Get())
			{
				if (!Container->CanAccept(Held.Id))
				{
					return EAstrosolStackResult::Nothing;
				}
			}
		}
		FAstrosolItemStack& Target = (*Slots)[Index];
		const bool bOther = !Target.IsEmpty() && Target.Id != Held.Id;
		const bool bWhole = Count >= Held.Count;
		if (bOther && !bWhole)
		{
			return EAstrosolStackResult::Nothing;
		}
		if (bOther && AstrosolStacks::Find(*Slots, Held.Id) == INDEX_NONE)
		{
			if (!bAllowSwap)
			{
				return EAstrosolStackResult::Nothing;
			}
			Swap(Target, Held);
			HeldSide = Side;
			HeldIndex = Index;
			TidyHotbar();
			return EAstrosolStackResult::Done;
		}
		FAstrosolItemStack Part = Held;
		Part.Count = FMath::Min(Count, Held.Count);
		if (!AstrosolStacks::Add(*Slots, Part, Index))
		{
			return EAstrosolStackResult::Full;
		}
	}

	Held.Count -= FMath::Min(Count, Held.Count);
	if (Held.Count <= 0)
	{
		Held = FAstrosolItemStack();
		HeldIndex = INDEX_NONE;
	}
	TidyHotbar();
	return EAstrosolStackResult::Done;
}

void UAstrosolInventoryComponent::ReturnHeld()
{
	if (!IsHolding())
	{
		return;
	}
	bool bReturned = false;
	if (HeldSide == EAstrosolStackSide::Converter && ConverterSlot == EAstrosolItemId::None)
	{
		ConverterSlot = Held.Id;
		bReturned = true;
	}
	else if (TArray<FAstrosolItemStack>* Home = SlotsFor(HeldSide))
	{
		bReturned = AstrosolStacks::Add(*Home, Held, HeldIndex);
	}
	if (!bReturned)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory return held"),
			TEXT("UAstrosolInventoryComponent::ReturnHeld"),
			FString::Printf(TEXT("No room to return %s where it came from; trying the other side"), AstrosolItems::DisplayName(Held.Id)));
		TArray<FAstrosolItemStack>* Other = SlotsFor(EAstrosolStackSide::Container);
		if (!AstrosolStacks::Add(Backpack, Held) && !(Other && AstrosolStacks::Add(*Other, Held)))
		{
			if (AstrosolItems::CanEquipInConverterSlot(Held.Id) && ConverterSlot == EAstrosolItemId::None)
			{
				ConverterSlot = Held.Id;
			}
			else
			{
				// Crafting keeps a slot free for the held stack, so this should not happen.
				AstrosolLogFailure(
					TEXT("AstrosolInventory return held"),
					TEXT("UAstrosolInventoryComponent::ReturnHeld"),
					TEXT("Every slot is taken, so the held stack stays on the cursor"));
				return;
			}
		}
	}
	Held = FAstrosolItemStack();
	HeldIndex = INDEX_NONE;
	TidyHotbar();
}

EAstrosolStackResult UAstrosolInventoryComponent::QuickMove(EAstrosolStackSide From, int32 Index)
{
	TArray<FAstrosolItemStack>* Source = SlotsFor(From);
	TArray<FAstrosolItemStack>* Target = SlotsFor(From == EAstrosolStackSide::Backpack ? EAstrosolStackSide::Container : EAstrosolStackSide::Backpack);
	if (!Source || !Target || !Source->IsValidIndex(Index) || (*Source)[Index].IsEmpty())
	{
		return EAstrosolStackResult::Nothing;
	}
	if (From == EAstrosolStackSide::Backpack)
	{
		if (UAstrosolContainerComponent* Container = OpenedContainer.Get())
		{
			if (!Container->CanAccept((*Source)[Index].Id))
			{
				return EAstrosolStackResult::Nothing;
			}
		}
	}
	if (!AstrosolStacks::Move(*Source, Index, *Target))
	{
		return EAstrosolStackResult::Full;
	}
	TidyHotbar();
	return EAstrosolStackResult::Done;
}

int32 UAstrosolInventoryComponent::MoveAllStacks(EAstrosolStackSide From)
{
	ReturnHeld();
	TArray<FAstrosolItemStack>* Source = SlotsFor(From);
	TArray<FAstrosolItemStack>* Target = SlotsFor(From == EAstrosolStackSide::Backpack ? EAstrosolStackSide::Container : EAstrosolStackSide::Backpack);
	if (!Source || !Target)
	{
		return 0;
	}
	const int32 Left = AstrosolStacks::MoveAll(*Source, *Target);
	TidyHotbar();
	return Left;
}

bool UAstrosolInventoryComponent::AssignHeldToHotbar(int32 HotbarIndex, bool bReturn)
{
	if (!IsHolding() || !Hotbar.IsValidIndex(HotbarIndex))
	{
		return false;
	}
	const EAstrosolItemId Id = Held.Id;
	if (HeldSide == EAstrosolStackSide::Container && CountItem(Id) <= 0)
	{
		// A hotbar shortcut needs the item in the backpack.
		if (!bReturn || !AstrosolStacks::Add(Backpack, Held))
		{
			return false;
		}
		Held = FAstrosolItemStack();
		HeldIndex = INDEX_NONE;
	}
	else if (bReturn)
	{
		ReturnHeld();
	}
	if (!IsHolding() && CountItem(Id) <= 0 && ConverterSlot != Id)
	{
		return false;
	}
	for (EAstrosolItemId& Slot : Hotbar)
	{
		if (Slot == Id)
		{
			Slot = EAstrosolItemId::None;
		}
	}
	Hotbar[HotbarIndex] = Id;
	return true;
}

bool UAstrosolInventoryComponent::CanUseStack(EAstrosolStackSide Side, int32 Index) const
{
	if (Side == EAstrosolStackSide::Converter)
	{
		return false;
	}
	const FAstrosolItemStack Stack = GetStack(Side, Index);
	return !Stack.IsEmpty() && AstrosolItems::IsConsumable(Stack.Id);
}

bool UAstrosolInventoryComponent::UseStack(EAstrosolStackSide Side, int32 Index)
{
	if (Side == EAstrosolStackSide::Backpack)
	{
		return UseBackpackItem(Index);
	}
	TArray<FAstrosolItemStack>* Slots = SlotsFor(Side);
	if (!Slots || !CanUseStack(Side, Index) || !ApplyConsumable((*Slots)[Index].Id))
	{
		return false;
	}
	AstrosolStacks::Take(*Slots, Index, 1);
	return true;
}

void UAstrosolInventoryComponent::StepCrafting()
{
	if (CraftQueue.Num() == 0)
	{
		return;
	}

	FAstrosolCraftJob& Job = CraftQueue[0];
	bool bStartedNow = false;
	if (!Job.bStarted)
	{
		if (!TryStartJob(Job))
		{
			return;
		}
		bStartedNow = true;
	}

	// Instant craft sets the running job's time to 0 on the next tick.
	// Ingredients are still consumed. A full backpack still pauses.
	if (AstrosolDevFlags::InstantCraft())
	{
		Job.RemainingSeconds = 0.0f;
		if (bStartedNow)
		{
			return;
		}
	}
	else
	{
		UAstrosolSurvivalComponent* Stats = Survival();
		const float EnergyPerSec = (Job.Station == FName(TEXT("retort")))
			? AstrosolItems::RetortEnergyPerSecondFromConfig()
			: AstrosolItems::CraftEnergyPerSecondFromConfig();
		if (Stats && !Stats->ConsumeSuitEnergy(EnergyPerSec * AstrosolInventory::StepSeconds))
		{
			return;
		}

		Job.RemainingSeconds = FMath::Max(0.0f, Job.RemainingSeconds - AstrosolInventory::StepSeconds);
	}

	if (Job.RemainingSeconds <= 0.0f)
	{
		if (TryFinishJob(Job))
		{
			CraftQueue.RemoveAt(0);
		}
	}
}

bool UAstrosolInventoryComponent::HasRecipeInputs(const FAstrosolCraftRecipe& Recipe) const
{
	for (int32 Index = 0; Index < Recipe.InputNum; ++Index)
	{
		if (CountItem(Recipe.Inputs[Index].Id) < Recipe.Inputs[Index].Count)
		{
			return false;
		}
	}

	return true;
}

bool UAstrosolInventoryComponent::ConsumeRecipeInputs(const FAstrosolCraftRecipe& Recipe)
{
	if (!HasRecipeInputs(Recipe))
	{
		return false;
	}

	for (int32 Index = 0; Index < Recipe.InputNum; ++Index)
	{
		if (!RemoveItem(Recipe.Inputs[Index].Id, Recipe.Inputs[Index].Count))
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory craft consume"),
				TEXT("UAstrosolInventoryComponent::ConsumeRecipeInputs"),
				TEXT("Could not take a listed recipe ingredient"));
			return false;
		}
	}

	return true;
}

bool UAstrosolInventoryComponent::TryStartJob(FAstrosolCraftJob& Job)
{
	if (IsHolding())
	{
		// Freeing a slot now could leave the stack on the cursor without a home.
		return false;
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId);
	if (!Recipe)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft start"),
			TEXT("UAstrosolInventoryComponent::TryStartJob"),
			TEXT("Craft job recipe is not in the list"));
		return false;
	}

	if (!AstrosolCraft::CrafterCanUse(GetCrafterTier(), Recipe->Tier))
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft start tier"),
			TEXT("UAstrosolInventoryComponent::TryStartJob"),
			TEXT("Craft job is above the suit crafter tier"));
		return false;
	}

	if (!HasRecipeInputs(*Recipe))
	{
		return false;
	}

	if (!ConsumeRecipeInputs(*Recipe))
	{
		return false;
	}

	Job.bStarted = true;
	Job.RemainingSeconds = Recipe->Seconds;
	if (Recipe->OutputNum > 0)
	{
		Job.OutputId = Recipe->Outputs[0].Id;
	}
	return true;
}

bool UAstrosolInventoryComponent::CanFitOutputs(const FAstrosolCraftRecipe& Recipe) const
{
	TArray<FAstrosolItemStack> Simulated = Backpack;
	if (IsHolding() && HeldSide == EAstrosolStackSide::Backpack)
	{
		// Keep room for the stack on the cursor.
		AstrosolStacks::Add(Simulated, Held, HeldIndex);
	}
	for (int32 OutputIndex = 0; OutputIndex < Recipe.OutputNum; ++OutputIndex)
	{
		const FAstrosolCraftAmount& Output = Recipe.Outputs[OutputIndex];
		bool bPlaced = false;
		for (FAstrosolItemStack& Stack : Simulated)
		{
			if (Stack.Id == Output.Id)
			{
				Stack.Count += Output.Count;
				bPlaced = true;
				break;
			}
		}
		if (bPlaced)
		{
			continue;
		}
		for (FAstrosolItemStack& Stack : Simulated)
		{
			if (Stack.IsEmpty())
			{
				Stack.Id = Output.Id;
				Stack.Key = Output.Key.IsNone() ? AstrosolItems::PieceKey(Output.Id) : Output.Key;
				Stack.Count = Output.Count;
				bPlaced = true;
				break;
			}
		}
		if (!bPlaced)
		{
			return false;
		}
	}
	return true;
}

bool UAstrosolInventoryComponent::TryFinishJob(FAstrosolCraftJob& Job)
{
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId);
	if (!Recipe)
	{
		AstrosolLogFailure(
			TEXT("AstrosolInventory craft finish"),
			TEXT("UAstrosolInventoryComponent::TryFinishJob"),
			TEXT("Finished craft job recipe is not in the list"));
		Job.RemainingSeconds = 0.0f;
		return false;
	}

	if (!CanFitOutputs(*Recipe))
	{
		Job.RemainingSeconds = 0.0f;
		return false;
	}

	for (int32 Index = 0; Index < Recipe->OutputNum; ++Index)
	{
		if (!AddItem(Recipe->Outputs[Index].Id, Recipe->Outputs[Index].Count))
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory craft deposit"),
				TEXT("UAstrosolInventoryComponent::TryFinishJob"),
				TEXT("Craft outputs fit in the check but a deposit still failed"));
			Job.RemainingSeconds = 0.0f;
			return false;
		}
	}
	return true;
}

UAstrosolSurvivalComponent* UAstrosolInventoryComponent::Survival() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UAstrosolSurvivalComponent>() : nullptr;
}
