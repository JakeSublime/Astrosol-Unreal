#include "AstrosolItemContainer.h"

#include "Astrosol.h"
#include "AstrosolGameConfig.h"

namespace AstrosolInventoryCfg
{
	float Num(const TCHAR* Key, float Fallback, float Min, float Max)
	{
		const float Value = AstrosolGameConfig::GetFloat(Key, Fallback);
		const float Clamped = FMath::Clamp(Value, Min, Max);
		if (Clamped != Value)
		{
			AstrosolLogFailure(
				TEXT("AstrosolInventory config"),
				TEXT("FAstrosolInventorySettings::Load"),
				FString::Printf(TEXT("%s %.3f is outside [%.3f, %.3f]; using %.3f"), Key, Value, Min, Max, Clamped));
		}
		return Clamped;
	}

	int32 Int(const TCHAR* Key, int32 Fallback, int32 Min, int32 Max)
	{
		return FMath::RoundToInt(Num(Key, Fallback, Min, Max));
	}

	bool Flag(const TCHAR* Key, bool bFallback)
	{
		return AstrosolGameConfig::GetInt(Key, bFallback ? 1 : 0) != 0;
	}
}

FAstrosolInventorySettings FAstrosolInventorySettings::Load()
{
	using namespace AstrosolInventoryCfg;
	using AstrosolGameConfig::GetBind;
	using AstrosolGameConfig::GetString;
	FAstrosolInventorySettings S;
	S.bSuppliesInLocker = Flag(TEXT("locker_holds_supplies"), true);
	S.LockerSlots = Int(TEXT("locker_slots"), 30, 1, 120);
	S.LockerName = GetString(TEXT("locker_name"), S.LockerName);
	S.LockerPrompt = GetString(TEXT("locker_prompt"), S.LockerPrompt);
	S.ReachCm = Num(TEXT("locker_reach_m"), 3.0f, 0.5f, 20.0f) * 100.0f;
	S.AimMarginCm = Num(TEXT("locker_aim_margin_cm"), 6.0f, 0.0f, 60.0f);
	S.CheckSeconds = Num(TEXT("locker_check_s"), 0.1f, 0.03f, 2.0f);
	S.bLockerFromSeat = Flag(TEXT("locker_from_seat"), true);

	S.SplitFraction = Num(TEXT("inventory_split_fraction"), 0.5f, 0.01f, 1.0f);
	S.bSplitRoundsUp = Flag(TEXT("inventory_split_round_up"), true);
	S.bSplitTakesSingle = Flag(TEXT("inventory_split_takes_single"), true);
	S.PlaceStep = Int(TEXT("inventory_place_step"), 1, 1, 100000);
	S.bSwapOnPlace = Flag(TEXT("inventory_swap_on_place"), true);
	S.bReturnOnOutsideClick = Flag(TEXT("inventory_return_on_outside_click"), true);
	S.bUseFromContainer = Flag(TEXT("inventory_use_from_container"), true);
	S.bClearHotbarOnStore = Flag(TEXT("inventory_clear_hotbar_on_store"), true);
	S.bCloseOnInteract = Flag(TEXT("inventory_close_on_interact"), true);

	S.CellSize = Num(TEXT("inventory_cell_px"), 80.0f, 40.0f, 160.0f);
	S.CellGap = Num(TEXT("inventory_cell_gap_px"), 4.0f, 0.0f, 20.0f);
	S.ContainerColumns = Int(TEXT("inventory_container_columns"), 6, 2, 12);
	S.ContainerMaxRows = Int(TEXT("inventory_container_max_rows"), 6, 1, 12);
	S.ButtonColumnWidth = Num(TEXT("inventory_button_column_px"), 150.0f, 80.0f, 400.0f);
	S.InfoStripHeight = Num(TEXT("inventory_info_strip_px"), 110.0f, 60.0f, 300.0f);
	S.BottomReserve = Num(TEXT("inventory_bottom_reserve_px"), 130.0f, 0.0f, 500.0f);
	S.BackdropOpacity = Num(TEXT("inventory_backdrop_opacity"), 0.45f, 0.0f, 1.0f);
	S.HeldIconScale = Num(TEXT("inventory_held_icon_scale"), 0.9f, 0.25f, 2.0f);
	S.HeldOpacity = Num(TEXT("inventory_held_opacity"), 0.95f, 0.1f, 1.0f);
	S.TakeAllLabel = GetString(TEXT("inventory_take_all_label"), S.TakeAllLabel);
	S.StoreAllLabel = GetString(TEXT("inventory_store_all_label"), S.StoreAllLabel);
	S.Accent = AstrosolGameConfig::GetColor(TEXT("inventory_accent_color"), S.Accent);

	S.InteractKey = GetBind(TEXT("interact"), EKeys::E);
	S.CloseKey = GetBind(TEXT("toggle_inventory"), EKeys::Tab);
	S.PickKey = GetBind(TEXT("inventory_pick"), EKeys::LeftMouseButton);
	S.SplitKey = GetBind(TEXT("inventory_split"), EKeys::RightMouseButton);
	S.QuickKey = GetBind(TEXT("inventory_quick_move"), EKeys::LeftShift);
	S.MenuKey = GetBind(TEXT("inventory_menu"), EKeys::MiddleMouseButton);
	S.ClearHotbarKey = GetBind(TEXT("inventory_clear_hotbar"), EKeys::RightMouseButton);
	return S;
}

int32 FAstrosolInventorySettings::SplitCount(int32 Count) const
{
	if (Count <= 0)
	{
		return 0;
	}
	if (Count == 1)
	{
		return bSplitTakesSingle ? 1 : 0;
	}
	const double Exact = static_cast<double>(Count) * SplitFraction;
	const int32 Taken = bSplitRoundsUp ? FMath::CeilToInt32(Exact - 1e-4) : FMath::FloorToInt32(Exact + 1e-4);
	return FMath::Clamp(Taken, 1, Count);
}

FString FAstrosolInventorySettings::KeyLabel(const FKey& Key)
{
	if (Key == EKeys::LeftMouseButton) return TEXT("Left click");
	if (Key == EKeys::RightMouseButton) return TEXT("Right click");
	if (Key == EKeys::MiddleMouseButton) return TEXT("Middle click");
	if (Key == EKeys::LeftShift || Key == EKeys::RightShift) return TEXT("Shift");
	if (Key == EKeys::LeftControl || Key == EKeys::RightControl) return TEXT("Ctrl");
	if (Key == EKeys::LeftAlt || Key == EKeys::RightAlt) return TEXT("Alt");
	return Key.GetDisplayName(false).ToString();
}

namespace AstrosolStacks
{
	FAstrosolItemStack Make(EAstrosolItemId Id, int32 Count)
	{
		FAstrosolItemStack Stack;
		if (Id != EAstrosolItemId::None && Count > 0)
		{
			Stack.Id = Id;
			Stack.Key = AstrosolItems::PieceKey(Id);
			Stack.Count = Count;
		}
		return Stack;
	}

	int32 Find(const TArray<FAstrosolItemStack>& Slots, EAstrosolItemId Id)
	{
		if (Id == EAstrosolItemId::None)
		{
			return INDEX_NONE;
		}
		return Slots.IndexOfByPredicate([Id](const FAstrosolItemStack& Stack) { return !Stack.IsEmpty() && Stack.Id == Id; });
	}

	int32 FindEmpty(const TArray<FAstrosolItemStack>& Slots)
	{
		return Slots.IndexOfByPredicate([](const FAstrosolItemStack& Stack) { return Stack.IsEmpty(); });
	}

	bool CanAdd(const TArray<FAstrosolItemStack>& Slots, EAstrosolItemId Id)
	{
		return Id != EAstrosolItemId::None && (Find(Slots, Id) != INDEX_NONE || FindEmpty(Slots) != INDEX_NONE);
	}

	bool Add(TArray<FAstrosolItemStack>& Slots, const FAstrosolItemStack& Stack, int32 Preferred)
	{
		if (Stack.IsEmpty() || Stack.Id == EAstrosolItemId::None)
		{
			return false;
		}
		const int32 Existing = Find(Slots, Stack.Id);
		if (Existing != INDEX_NONE)
		{
			Slots[Existing].Count += Stack.Count;
			return true;
		}
		const int32 Target = Slots.IsValidIndex(Preferred) && Slots[Preferred].IsEmpty() ? Preferred : FindEmpty(Slots);
		if (Target == INDEX_NONE)
		{
			return false;
		}
		Slots[Target] = Stack;
		if (Slots[Target].Key.IsNone())
		{
			Slots[Target].Key = AstrosolItems::PieceKey(Stack.Id);
		}
		return true;
	}

	FAstrosolItemStack Take(TArray<FAstrosolItemStack>& Slots, int32 Index, int32 Count)
	{
		if (!Slots.IsValidIndex(Index) || Slots[Index].IsEmpty() || Count <= 0)
		{
			return FAstrosolItemStack();
		}
		FAstrosolItemStack Taken = Slots[Index];
		Taken.Count = FMath::Min(Count, Slots[Index].Count);
		Slots[Index].Count -= Taken.Count;
		if (Slots[Index].Count <= 0)
		{
			Slots[Index] = FAstrosolItemStack();
		}
		return Taken;
	}

	bool Move(TArray<FAstrosolItemStack>& From, int32 Index, TArray<FAstrosolItemStack>& To)
	{
		if (&From == &To || !From.IsValidIndex(Index) || From[Index].IsEmpty())
		{
			return false;
		}
		if (!Add(To, From[Index]))
		{
			return false;
		}
		From[Index] = FAstrosolItemStack();
		return true;
	}

	int32 MoveAll(TArray<FAstrosolItemStack>& From, TArray<FAstrosolItemStack>& To)
	{
		int32 Left = 0;
		for (int32 Index = 0; Index < From.Num(); ++Index)
		{
			if (!From[Index].IsEmpty() && !Move(From, Index, To))
			{
				++Left;
			}
		}
		return Left;
	}
}

UAstrosolContainerComponent::UAstrosolContainerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UAstrosolContainerComponent::Setup(const FString& InTitle, int32 SlotCount)
{
	Title = InTitle;
	Slots.Reset();
	Slots.SetNum(FMath::Max(SlotCount, 1));
}
