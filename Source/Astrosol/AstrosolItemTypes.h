#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.generated.h"

/**
 * Runtime handle for one piece of content. The content registry hands these out when it
 * loads assets/content, so the number means nothing between runs. Use the piece key for that.
 */
enum class EAstrosolItemId : uint16
{
	None = 0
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

/** Runtime handle for one recipe, handed out by the content registry. */
enum class EAstrosolRecipeId : uint16
{
	None = 0
};

USTRUCT(BlueprintType)
struct FAstrosolItemStack
{
	GENERATED_BODY()

	UPROPERTY()
	FName Key;

	EAstrosolItemId Id = EAstrosolItemId::None;

	UPROPERTY()
	int32 Count = 0;

	bool IsEmpty() const { return (Key.IsNone() && Id == EAstrosolItemId::None) || Count <= 0; }
};

USTRUCT(BlueprintType)
struct FAstrosolCraftJob
{
	GENERATED_BODY()

	EAstrosolRecipeId RecipeId = EAstrosolRecipeId::None;

	EAstrosolItemId OutputId = EAstrosolItemId::None;

	UPROPERTY()
	float RemainingSeconds = 0.0f;

	UPROPERTY()
	bool bStarted = false;

	FName Station;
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
	/** Mining time multiplier of that tool. 1 when ToolId is not a tool. */
	float ConverterMultiplier(EAstrosolItemId ToolId);
	/** Every piece a player can carry, sorted by display name. Air and bedrock are left out. */
	void GetAllItems(TArray<EAstrosolItemId>& OutIds);
	float ConsumableRestore(EAstrosolItemId Id);
	FName ConsumableUseKind(EAstrosolItemId Id);
	EAstrosolItemId YieldItemId(EAstrosolItemId VoxelId);
	float MineEnergyCost(EAstrosolItemId Id);
	float MineEnergyScaleFromConfig();
	float PlaceCooldownFromConfig();
	float MineReachCmFromConfig();
	float CraftEnergyPerSecondFromConfig();
	float RetortEnergyPerSecondFromConfig();
}
