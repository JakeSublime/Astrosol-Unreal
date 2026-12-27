#pragma once

#include "CoreMinimal.h"

class UAstrosolConsumableDefinition;
class UAstrosolEquipmentDefinition;
class UAstrosolItemDefinition;
class UAstrosolRecipeDefinition;
class UAstrosolVoxelDefinition;
class UObject;

/** Old Godot piece.cfg values used when a Data Asset or JSON piece is missing. */
namespace AstrosolContentSeed
{
	void ExpectedVoxelKeys(TArray<FName>& OutKeys);
	void ExpectedItemKeys(TArray<FName>& OutKeys);
	void ExpectedConsumableKeys(TArray<FName>& OutKeys);
	void ExpectedEquipmentKeys(TArray<FName>& OutKeys);
	void ExpectedRecipeKeys(TArray<FName>& OutKeys);

	UAstrosolVoxelDefinition* MakeVoxel(UObject* Outer, FName PieceKey);
	UAstrosolItemDefinition* MakeItem(UObject* Outer, FName PieceKey);
	UAstrosolConsumableDefinition* MakeConsumable(UObject* Outer, FName PieceKey);
	UAstrosolEquipmentDefinition* MakeEquipment(UObject* Outer, FName PieceKey);
	UAstrosolRecipeDefinition* MakeRecipe(UObject* Outer, FName PieceKey);

	FString AssetPathFor(const TCHAR* Folder, FName PieceKey);
	FString JsonPathFor(const TCHAR* Folder, FName PieceKey);
}
