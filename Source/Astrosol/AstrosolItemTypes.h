#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.generated.h"

UENUM(BlueprintType)
enum class EAstrosolItemId : uint8
{
	None,
	Suit,
	Converter,
	Oxygen,
	Water,
	Recharger,
	Ration,
	Ice,
	MedKit,
	RepairKit,
	Hydrogen,
	Regolith,
	Basalt,
	RegolithSand,
	BasaltSand,
	CopperOre,
	IronOre,
	Bauxite,
	CopperIngot,
	IronIngot,
	AluminumIngot,
	Electrolyte
};

UENUM(BlueprintType)
enum class EAstrosolCraftTier : uint8
{
	Survival = 0,
	Basic = 1,
	Intermediate = 2,
	Advanced = 3,
	Ultimate = 4
};

UENUM(BlueprintType)
enum class EAstrosolRecipeId : uint8
{
	None,
	Water,
	OxygenHydrogen,
	RegolithSand,
	BasaltSand,
	CopperIngots,
	IronIngots,
	AluminumIngots,
	Electrolyte,
	BasicSuitRecharger
};

USTRUCT(BlueprintType)
struct FAstrosolItemStack
{
	GENERATED_BODY()

	UPROPERTY()
	EAstrosolItemId Id = EAstrosolItemId::None;

	UPROPERTY()
	int32 Count = 0;

	bool IsEmpty() const { return Id == EAstrosolItemId::None || Count <= 0; }
};

USTRUCT(BlueprintType)
struct FAstrosolCraftJob
{
	GENERATED_BODY()

	UPROPERTY()
	EAstrosolRecipeId RecipeId = EAstrosolRecipeId::None;

	UPROPERTY()
	EAstrosolItemId OutputId = EAstrosolItemId::None;

	UPROPERTY()
	float RemainingSeconds = 0.0f;

	UPROPERTY()
	bool bStarted = false;
};

namespace AstrosolItems
{
	inline constexpr int32 BackpackSlots = 24;
	inline constexpr int32 HotbarSlots = 9;
	inline constexpr int32 UpgradeSlots = 3;
	inline constexpr int32 CraftQueueSlots = 8;
	inline constexpr float CraftEnergyPerSecond = 0.1f;
	inline constexpr float ConsumableRestore = 40.0f;

	inline const TCHAR* DisplayName(EAstrosolItemId Id)
	{
		switch (Id)
		{
		case EAstrosolItemId::Suit: return TEXT("Suit");
		case EAstrosolItemId::Converter: return TEXT("Converter");
		case EAstrosolItemId::Oxygen: return TEXT("Oxygen");
		case EAstrosolItemId::Water: return TEXT("Water");
		case EAstrosolItemId::Recharger: return TEXT("Recharger");
		case EAstrosolItemId::Ration: return TEXT("Ration");
		case EAstrosolItemId::Ice: return TEXT("Ice");
		case EAstrosolItemId::MedKit: return TEXT("Med kit");
		case EAstrosolItemId::RepairKit: return TEXT("Repair kit");
		case EAstrosolItemId::Hydrogen: return TEXT("Hydrogen");
		case EAstrosolItemId::Regolith: return TEXT("Regolith");
		case EAstrosolItemId::Basalt: return TEXT("Basalt");
		case EAstrosolItemId::RegolithSand: return TEXT("Regolith sand");
		case EAstrosolItemId::BasaltSand: return TEXT("Basalt sand");
		case EAstrosolItemId::CopperOre: return TEXT("Copper ore");
		case EAstrosolItemId::IronOre: return TEXT("Iron ore");
		case EAstrosolItemId::Bauxite: return TEXT("Bauxite");
		case EAstrosolItemId::CopperIngot: return TEXT("Copper ingot");
		case EAstrosolItemId::IronIngot: return TEXT("Iron ingot");
		case EAstrosolItemId::AluminumIngot: return TEXT("Aluminum ingot");
		case EAstrosolItemId::Electrolyte: return TEXT("Electrolyte");
		default: return TEXT("");
		}
	}

	inline const TCHAR* IconPath(EAstrosolItemId Id)
	{
		switch (Id)
		{
		case EAstrosolItemId::Suit: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_Suit.T_Icon_Suit");
		case EAstrosolItemId::Converter: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_MatterConverter.T_Icon_MatterConverter");
		case EAstrosolItemId::Oxygen: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_Oxygen.T_Icon_Oxygen");
		case EAstrosolItemId::Water: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_Water.T_Icon_Water");
		case EAstrosolItemId::Recharger: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasicSuitRecharger.T_Icon_BasicSuitRecharger");
		case EAstrosolItemId::Ration: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_EmergencyRation.T_Icon_EmergencyRation");
		case EAstrosolItemId::Ice: return TEXT("/Game/Astrosol/Terrain/Ice/Textures/T_ice_A.T_ice_A");
		case EAstrosolItemId::MedKit: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_MedKit.T_Icon_MedKit");
		case EAstrosolItemId::RepairKit: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_SuitRepairKit.T_Icon_SuitRepairKit");
		case EAstrosolItemId::Hydrogen: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_Hydrogen.T_Icon_Hydrogen");
		case EAstrosolItemId::Regolith: return TEXT("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_A.T_regolith_A");
		case EAstrosolItemId::Basalt: return TEXT("/Game/Astrosol/Terrain/Basalt/Textures/T_basalt_A.T_basalt_A");
		case EAstrosolItemId::RegolithSand: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_RegolithSand.T_Icon_RegolithSand");
		case EAstrosolItemId::BasaltSand: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasaltSand.T_Icon_BasaltSand");
		case EAstrosolItemId::CopperOre: return TEXT("/Game/Astrosol/Terrain/NativeCopper/Textures/T_native_copper_A.T_native_copper_A");
		case EAstrosolItemId::IronOre: return TEXT("/Game/Astrosol/Terrain/NativeIron/Textures/T_native_iron_A.T_native_iron_A");
		case EAstrosolItemId::Bauxite: return TEXT("/Game/Astrosol/Terrain/Anorthite/Textures/T_anorthite_A.T_anorthite_A");
		case EAstrosolItemId::CopperIngot: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_CopperIngot.T_Icon_CopperIngot");
		case EAstrosolItemId::IronIngot: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_IronIngot.T_Icon_IronIngot");
		case EAstrosolItemId::AluminumIngot: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_AluminumIngot.T_Icon_AluminumIngot");
		case EAstrosolItemId::Electrolyte: return TEXT("/Game/Astrosol/UI/Icons/T_Icon_Electrolyte.T_Icon_Electrolyte");
		default: return TEXT("");
		}
	}

	inline bool IsConsumable(EAstrosolItemId Id)
	{
		return Id == EAstrosolItemId::Oxygen
			|| Id == EAstrosolItemId::Water
			|| Id == EAstrosolItemId::Recharger
			|| Id == EAstrosolItemId::Ration
			|| Id == EAstrosolItemId::MedKit
			|| Id == EAstrosolItemId::RepairKit;
	}
}
