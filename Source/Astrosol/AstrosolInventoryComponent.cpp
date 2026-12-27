#include "AstrosolInventoryComponent.h"

#include "Astrosol.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolDevFlags.h"
#include "AstrosolGameConfig.h"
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

FString UAstrosolInventoryComponent::GetCraftStatus() const
{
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

	if (Recipe.bEitherSand)
	{
		const int32 Sands = CountItem(EAstrosolItemId::RegolithSand) + CountItem(EAstrosolItemId::BasaltSand);
		Affordable = FMath::Min(Affordable, Sands);
	}

	return Affordable == MAX_int32 ? 0 : FMath::Max(0, Affordable);
}

int32 UAstrosolInventoryComponent::GetMaxCrafts(EAstrosolRecipeId RecipeId) const
{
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

bool UAstrosolInventoryComponent::QueueRecipe(EAstrosolRecipeId RecipeId, int32 Count)
{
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
	return ConverterSlot == EAstrosolItemId::Converter;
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

	FAstrosolItemStack& Target = Backpack[BackpackIndex];
	if (Target.IsEmpty())
	{
		Target.Id = EAstrosolItemId::Converter;
		Target.Key = AstrosolItems::PieceKey(EAstrosolItemId::Converter);
		Target.Count = 1;
		ConverterSlot = EAstrosolItemId::None;
		return true;
	}
	if (Target.Id == EAstrosolItemId::Converter)
	{
		Target.Count += 1;
		ConverterSlot = EAstrosolItemId::None;
		return true;
	}

	AstrosolLogFailure(
		TEXT("AstrosolInventory unequip converter"),
		TEXT("UAstrosolInventoryComponent::UnequipConverterToBackpack"),
		TEXT("Converter can leave the tool slot only into an empty backpack cell or a converter stack"));
	return false;
}

bool UAstrosolInventoryComponent::EquipConverterFromBackpack(int32 BackpackIndex)
{
	if (!Backpack.IsValidIndex(BackpackIndex) || Backpack[BackpackIndex].IsEmpty())
	{
		return false;
	}
	if (!AstrosolItems::CanEquipInConverterSlot(Backpack[BackpackIndex].Id))
	{
		return false;
	}

	if (HasConverterEquipped())
	{
		Backpack[BackpackIndex].Id = EAstrosolItemId::Converter;
		Backpack[BackpackIndex].Key = AstrosolItems::PieceKey(EAstrosolItemId::Converter);
		Backpack[BackpackIndex].Count = 1;
		ConverterSlot = EAstrosolItemId::Converter;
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
	ConverterSlot = EAstrosolItemId::Converter;
	return true;
}

void UAstrosolInventoryComponent::GiveStartingKit()
{
	SuitSlot = EAstrosolItemId::Suit;
	ConverterSlot = EAstrosolItemId::Converter;
	AddItem(EAstrosolItemId::Oxygen, AstrosolGameConfig::GetInt(TEXT("oxygen"), 1));
	AddItem(EAstrosolItemId::Water, AstrosolGameConfig::GetInt(TEXT("water"), 1));
	AddItem(EAstrosolItemId::Recharger, AstrosolGameConfig::GetInt(TEXT("basic_suit_recharger"), 1));
	AddItem(EAstrosolItemId::Ration, AstrosolGameConfig::GetInt(TEXT("emergency_ration"), 3));
	AddItem(EAstrosolItemId::MedKit, AstrosolGameConfig::GetInt(TEXT("med_kit"), 3));
	AddItem(EAstrosolItemId::RepairKit, AstrosolGameConfig::GetInt(TEXT("suit_repair_kit"), 3));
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
		if (Stats && !Stats->ConsumeSuitEnergy(AstrosolItems::CraftEnergyPerSecondFromConfig() * AstrosolInventory::StepSeconds))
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

	if (Recipe.bEitherSand
		&& CountItem(EAstrosolItemId::RegolithSand) < 1
		&& CountItem(EAstrosolItemId::BasaltSand) < 1)
	{
		return false;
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

	if (Recipe.bEitherSand)
	{
		const EAstrosolItemId SandId = CountItem(EAstrosolItemId::RegolithSand) > 0
			? EAstrosolItemId::RegolithSand
			: EAstrosolItemId::BasaltSand;
		if (!RemoveItem(SandId, 1))
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory craft sand"),
				TEXT("UAstrosolInventoryComponent::ConsumeRecipeInputs"),
				TEXT("Electrolyte craft could not take either sand"));
			return false;
		}
	}

	return true;
}

bool UAstrosolInventoryComponent::TryStartJob(FAstrosolCraftJob& Job)
{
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
