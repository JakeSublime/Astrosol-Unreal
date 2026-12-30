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
	Electrolyte,
	Gabbro,
	Peridotite,
	Bedrock,
	Ilmenite,
	Breccia,
	DarkBasalt,
	Norite,
	Pyroxenite,
	HotPeridotite,
	Cristobalite,
	NativeIron,
	NativeCopper,
	Anorthite,
	Troilite,
	Taenite,
	Chromite,
	Thorite,
	Merrillite,
	Olivine,
	Diamond,
	Zircon,
	Wolframite,
	Rock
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
	ElectrolyteFromBasaltSand,
	BasicSuitRecharger
};

USTRUCT(BlueprintType)
struct FAstrosolItemStack
{
	GENERATED_BODY()

	UPROPERTY()
	FName Key;

	UPROPERTY()
	EAstrosolItemId Id = EAstrosolItemId::None;

	UPROPERTY()
	int32 Count = 0;

	bool IsEmpty() const { return (Key.IsNone() && Id == EAstrosolItemId::None) || Count <= 0; }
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
	inline constexpr int32 BackpackSlots = 30;
	inline constexpr int32 BackpackColumns = 6;
	inline constexpr int32 HotbarSlots = 9;
	inline constexpr int32 UpgradeSlots = 3;
	inline constexpr int32 CraftQueueSlots = 8;
	inline constexpr float CraftEnergyPerSecond = 0.1f;
	inline constexpr float MineEnergyScale = 0.1f;
	inline constexpr float PlaceCooldownSeconds = 0.05f;
	inline constexpr float PlaceBeamSeconds = 0.25f;
	inline constexpr float MineReachCm = 600.0f;
	// PROTECTED FIX: 80 cm mine radius. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// Must stay under one voxel (100 cm). At 80 cm, centered on a voxel, only that voxel
	// opens. 100 cm or more can open neighbors, and the hole shape and spike trim depend on
	// this value.
	inline constexpr float MineEditRadiusCm = 80.0f;

	FName PieceKey(EAstrosolItemId Id);
	EAstrosolItemId ItemIdFromKey(FName Key);
	const TCHAR* DisplayName(EAstrosolItemId Id);
	const TCHAR* Blurb(EAstrosolItemId Id);
	const TCHAR* VoxelAlbedoPng(EAstrosolItemId Id);
	const TCHAR* IconPath(EAstrosolItemId Id);
	bool IsConsumable(EAstrosolItemId Id);
	bool IsPlaceable(EAstrosolItemId Id);
	bool CanEquipInConverterSlot(EAstrosolItemId Id);
	float MineSeconds(EAstrosolItemId Id);
	float ConverterMultiplier();
	float ConsumableRestore(EAstrosolItemId Id);
	FName ConsumableUseKind(EAstrosolItemId Id);
	EAstrosolItemId YieldItemId(EAstrosolItemId VoxelId);
	float MineEnergyCost(EAstrosolItemId Id);
	float MineEnergyScaleFromConfig();
	float PlaceCooldownFromConfig();
	float MineReachCmFromConfig();
	float CraftEnergyPerSecondFromConfig();
}
