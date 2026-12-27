#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "AstrosolContentRegistry.generated.h"

class UAstrosolConsumableDefinition;
class UAstrosolEquipmentDefinition;
class UAstrosolItemDefinition;
class UAstrosolRecipeDefinition;
class UAstrosolVoxelDefinition;

/**
 * Loads voxel, item, consumable, equipment, and recipe pieces at game start.
 * Prefers editor Data Assets, then the JSON piece files, then the built-in seed table.
 */
UCLASS()
class ASTROSOL_API UAstrosolContentRegistry : public UObject
{
	GENERATED_BODY()

public:
	static UAstrosolContentRegistry* Get();
	static void LoadAtStartup();

	const UAstrosolVoxelDefinition* FindVoxel(FName PieceKey) const;
	const UAstrosolItemDefinition* FindItem(FName PieceKey) const;
	const UAstrosolConsumableDefinition* FindConsumable(FName PieceKey) const;
	const UAstrosolEquipmentDefinition* FindEquipment(FName PieceKey) const;
	const UAstrosolRecipeDefinition* FindRecipeAsset(FName PieceKey) const;
	const UAstrosolRecipeDefinition* FindRecipeAssetById(EAstrosolRecipeId RecipeId) const;

	void GetRecipeAssets(TArray<const UAstrosolRecipeDefinition*>& OutRecipes) const;

	FName KeyForItemId(EAstrosolItemId Id) const;
	EAstrosolItemId ItemIdForKey(FName PieceKey) const;
	FName KeyForRecipeId(EAstrosolRecipeId RecipeId) const;
	EAstrosolRecipeId RecipeIdForKey(FName PieceKey) const;

	const TCHAR* DisplayName(EAstrosolItemId Id) const;
	const TCHAR* Blurb(EAstrosolItemId Id) const;
	const TCHAR* Picture(EAstrosolItemId Id) const;
	const TCHAR* VoxelAlbedoPng(EAstrosolItemId Id) const;
	const TCHAR* IconPath(EAstrosolItemId Id) const;

	bool IsConsumable(EAstrosolItemId Id) const;
	bool IsPlaceable(EAstrosolItemId Id) const;
	bool CanEquipInConverterSlot(EAstrosolItemId Id) const;
	float MineSeconds(EAstrosolItemId Id) const;
	float ConsumableRestore(EAstrosolItemId Id) const;
	FName ConsumableUseKind(EAstrosolItemId Id) const;
	float ConverterMultiplier() const;
	FName YieldItemKey(EAstrosolItemId VoxelId) const;

	bool IsLoaded() const { return bLoaded; }

private:
	UPROPERTY()
	TMap<FName, TObjectPtr<UAstrosolVoxelDefinition>> Voxels;

	UPROPERTY()
	TMap<FName, TObjectPtr<UAstrosolItemDefinition>> Items;

	UPROPERTY()
	TMap<FName, TObjectPtr<UAstrosolEquipmentDefinition>> Equipment;

	UPROPERTY()
	TMap<FName, TObjectPtr<UAstrosolRecipeDefinition>> Recipes;

	TArray<FName> RecipeOrder;
	TArray<FString> DisplayNames;
	TArray<FString> Blurbs;
	TArray<FString> Pictures;
	TArray<FString> VoxelPngs;
	TArray<FString> IconPaths;

	bool bLoaded = false;

	void LoadAll();
	void CacheUiStrings();
	void RegisterVoxel(UAstrosolVoxelDefinition* Voxel);
	void RegisterItem(UAstrosolItemDefinition* Item);
	void RegisterEquipment(UAstrosolEquipmentDefinition* Piece);
	void RegisterRecipe(UAstrosolRecipeDefinition* Recipe);
};
