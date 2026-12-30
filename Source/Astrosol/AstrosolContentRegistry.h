#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"
#include "AstrosolTerrainMaterials.h"
#include "AstrosolContentRegistry.generated.h"

class UAstrosolConsumableDefinition;
class UAstrosolEquipmentDefinition;
class UAstrosolItemDefinition;
class UAstrosolRecipeDefinition;
class UAstrosolVoxelDefinition;

/**
 * Loads voxel, item, consumable, equipment, and recipe pieces from assets/content.
 * Runtime ids are assigned at load and stay valid for that load only.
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
	bool CanEquipInSuitSlot(EAstrosolItemId Id) const;
	float MineSeconds(EAstrosolItemId Id) const;
	float ConsumableRestore(EAstrosolItemId Id) const;
	FName ConsumableUseKind(EAstrosolItemId Id) const;
	float ConverterMultiplier() const;
	float ConverterMultiplier(EAstrosolItemId ToolId) const;
	FName YieldItemKey(EAstrosolItemId VoxelId) const;
	EAstrosolItemId YieldItemId(EAstrosolItemId VoxelId) const;

	void GetAllItems(TArray<EAstrosolItemId>& OutIds) const;
	const FAstrosolTerrainTable& GetTerrainTable() const;
	int32 GetLoadGeneration() const { return LoadGeneration; }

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

	/** Previous loads stay rooted so a cached definition pointer cannot dangle. */
	UPROPERTY()
	TArray<TObjectPtr<UObject>> RetiredPieces;

	TArray<FName> RecipeOrder;
	TArray<FName> ItemKeys;
	TArray<FString> DisplayNames;
	TArray<FString> Blurbs;
	TArray<FString> Pictures;
	TArray<FString> VoxelPngs;
	TArray<FString> IconPaths;
	TArray<float> MineSecondsById;
	TArray<float> RestoreById;
	TArray<FName> UseKindById;
	TArray<FName> YieldKeyById;
	TArray<EAstrosolItemId> YieldIdById;
	TArray<uint8> ConsumableById;
	TArray<uint8> PlaceableById;
	TArray<uint8> ToolById;
	TArray<uint8> SuitById;
	TArray<float> ToolMultiplierById;
	TMap<FName, EAstrosolItemId> ItemIdByKey;
	TMap<FName, EAstrosolRecipeId> RecipeIdByKey;
	TArray<FName> RecipeKeys;
	TArray<EAstrosolItemId> CarryableIds;

	FAstrosolTerrainTable TerrainTable;
	bool bLoaded = false;
	int32 LoadGeneration = 0;

	void LoadAll();
	void RetireCurrentPieces();
	void AssignItemIds();
	void AssignRecipeIds();
	void CacheUiStrings();
	void BuildTerrainTable();
	void RegisterVoxel(UAstrosolVoxelDefinition* Voxel);
	void RegisterItem(UAstrosolItemDefinition* Item);
	void RegisterEquipment(UAstrosolEquipmentDefinition* Piece);
	void RegisterRecipe(UAstrosolRecipeDefinition* Recipe);
	FName NormalizeKey(FName PieceKey) const;
};
