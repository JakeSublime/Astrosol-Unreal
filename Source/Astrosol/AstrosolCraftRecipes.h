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
	FString Category;
	FName Group;
	FName Station;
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
		OutRecipe.Category = Asset.Category;
		OutRecipe.Group = Asset.Group;
		OutRecipe.Station = Asset.Station.IsNone() ? FName(TEXT("suit")) : Asset.Station;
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
			if (!Asset || !Asset->bEnabled)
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

	inline bool StationMatches(const FAstrosolCraftRecipe& Recipe, FName Station)
	{
		const FName Wanted = Station.IsNone() ? FName(TEXT("suit")) : Station;
		const FName Have = Recipe.Station.IsNone() ? FName(TEXT("suit")) : Recipe.Station;
		if (Wanted == FName(TEXT("crafter")))
		{
			return Have == Wanted || Have == FName(TEXT("suit"));
		}
		return Have == Wanted;
	}

	inline void RecipesForCrafter(EAstrosolCraftTier CrafterTier, TArray<EAstrosolRecipeId>& OutIds, FName Station = FName(TEXT("suit")))
	{
		OutIds.Reset();
		EnsureCache();
		for (const FAstrosolCraftRecipe& Recipe : CachedRecipes())
		{
			if (CrafterCanUse(CrafterTier, Recipe.Tier) && StationMatches(Recipe, Station))
			{
				OutIds.Add(Recipe.Id);
			}
		}
	}

	/** Every way this crafter can make the same thing as Id, in display order. Just Id when it has no group. */
	inline TArray<EAstrosolRecipeId> OptionsFor(EAstrosolRecipeId Id, EAstrosolCraftTier CrafterTier, FName Station = FName(TEXT("suit")))
	{
		TArray<EAstrosolRecipeId> Options;
		const FAstrosolCraftRecipe* Recipe = FindRecipe(Id);
		if (!Recipe)
		{
			return Options;
		}
		if (Recipe->Group.IsNone())
		{
			Options.Add(Id);
			return Options;
		}
		for (const FAstrosolCraftRecipe& Other : CachedRecipes())
		{
			if (Other.Group == Recipe->Group && CrafterCanUse(CrafterTier, Other.Tier) && StationMatches(Other, Station))
			{
				Options.Add(Other.Id);
			}
		}
		return Options;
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
