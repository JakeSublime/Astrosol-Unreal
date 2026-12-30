#pragma once

#include "CoreMinimal.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolItemTypes.h"
#include "AstrosolRecipeDefinition.h"

struct FAstrosolCraftAmount
{
	EAstrosolItemId Id = EAstrosolItemId::None;
	FName Key;
	int32 Count = 0;
};

struct FAstrosolCraftRecipe
{
	EAstrosolRecipeId Id = EAstrosolRecipeId::None;
	FName Key;
	FString Title;
	EAstrosolCraftTier Tier = EAstrosolCraftTier::Survival;
	float Seconds = 0.0f;
	TArray<FAstrosolCraftAmount> Inputs;
	int32 InputNum = 0;
	TArray<FAstrosolCraftAmount> Outputs;
	int32 OutputNum = 0;
	EAstrosolItemId DisplayId = EAstrosolItemId::None;
	FString Blurb;
};

namespace AstrosolCraft
{
	inline void FillRecipe(const UAstrosolRecipeDefinition& Asset, FAstrosolCraftRecipe& OutRecipe)
	{
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		OutRecipe = FAstrosolCraftRecipe();
		OutRecipe.Key = Asset.PieceKey;
		OutRecipe.Id = Content ? Content->RecipeIdForKey(Asset.PieceKey) : EAstrosolRecipeId::None;
		OutRecipe.Title = Asset.Title;
		OutRecipe.Tier = Asset.Tier;
		OutRecipe.Seconds = Asset.Seconds;
		OutRecipe.Blurb = Asset.Blurb;
		OutRecipe.InputNum = Asset.Inputs.Num();
		OutRecipe.Inputs.Reserve(OutRecipe.InputNum);
		for (int32 Index = 0; Index < OutRecipe.InputNum; ++Index)
		{
			FAstrosolCraftAmount Amount;
			Amount.Key = Asset.Inputs[Index].PieceKey;
			Amount.Count = Asset.Inputs[Index].Count;
			Amount.Id = Content ? Content->ItemIdForKey(Asset.Inputs[Index].PieceKey) : EAstrosolItemId::None;
			OutRecipe.Inputs.Add(Amount);
		}
		OutRecipe.OutputNum = Asset.Outputs.Num();
		OutRecipe.Outputs.Reserve(OutRecipe.OutputNum);
		for (int32 Index = 0; Index < OutRecipe.OutputNum; ++Index)
		{
			FAstrosolCraftAmount Amount;
			Amount.Key = Asset.Outputs[Index].PieceKey;
			Amount.Count = Asset.Outputs[Index].Count;
			Amount.Id = Content ? Content->ItemIdForKey(Asset.Outputs[Index].PieceKey) : EAstrosolItemId::None;
			OutRecipe.Outputs.Add(Amount);
		}
		OutRecipe.DisplayId = OutRecipe.OutputNum > 0 ? OutRecipe.Outputs[0].Id : EAstrosolItemId::None;
	}

	inline TArray<FAstrosolCraftRecipe>& CachedRecipes()
	{
		static TArray<FAstrosolCraftRecipe> Cached;
		return Cached;
	}

	inline int32& CachedGeneration()
	{
		static int32 Generation = INDEX_NONE;
		return Generation;
	}

	inline void RebuildCache()
	{
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		TArray<FAstrosolCraftRecipe>& Cached = CachedRecipes();
		Cached.Reset();
		if (!Content)
		{
			CachedGeneration() = INDEX_NONE;
			return;
		}
		TArray<const UAstrosolRecipeDefinition*> Assets;
		Content->GetRecipeAssets(Assets);
		for (const UAstrosolRecipeDefinition* Asset : Assets)
		{
			if (!Asset)
			{
				continue;
			}
			FAstrosolCraftRecipe Recipe;
			FillRecipe(*Asset, Recipe);
			Cached.Add(Recipe);
		}
		CachedGeneration() = Content->GetLoadGeneration();
	}

	inline void EnsureCache()
	{
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		if (!Content)
		{
			return;
		}
		if (CachedGeneration() != Content->GetLoadGeneration())
		{
			RebuildCache();
		}
	}

	inline const FAstrosolCraftRecipe* FindRecipe(EAstrosolRecipeId Id)
	{
		EnsureCache();
		for (const FAstrosolCraftRecipe& Recipe : CachedRecipes())
		{
			if (Recipe.Id == Id)
			{
				return &Recipe;
			}
		}
		return nullptr;
	}

	inline bool CrafterCanUse(EAstrosolCraftTier CrafterTier, EAstrosolCraftTier RecipeTier)
	{
		return static_cast<uint8>(RecipeTier) <= static_cast<uint8>(CrafterTier);
	}

	inline void RecipesForCrafter(EAstrosolCraftTier CrafterTier, TArray<EAstrosolRecipeId>& OutIds)
	{
		OutIds.Reset();
		EnsureCache();
		for (const FAstrosolCraftRecipe& Recipe : CachedRecipes())
		{
			if (CrafterCanUse(CrafterTier, Recipe.Tier))
			{
				OutIds.Add(Recipe.Id);
			}
		}
	}

	inline FString IngredientLine(const FAstrosolCraftRecipe& Recipe)
	{
		FString Line;
		for (int32 Index = 0; Index < Recipe.InputNum; ++Index)
		{
			if (Index > 0)
			{
				Line += TEXT(", ");
			}
			Line += FString::Printf(
				TEXT("%d %s"),
				Recipe.Inputs[Index].Count,
				AstrosolItems::DisplayName(Recipe.Inputs[Index].Id));
		}
		Line += TEXT("  →  ");
		for (int32 Index = 0; Index < Recipe.OutputNum; ++Index)
		{
			if (Index > 0)
			{
				Line += TEXT(", ");
			}
			Line += FString::Printf(
				TEXT("%d %s"),
				Recipe.Outputs[Index].Count,
				AstrosolItems::DisplayName(Recipe.Outputs[Index].Id));
		}
		return Line;
	}
}
