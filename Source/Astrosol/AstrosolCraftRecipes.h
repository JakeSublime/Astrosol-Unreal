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
	FAstrosolCraftAmount Inputs[3];
	int32 InputNum = 0;
	FAstrosolCraftAmount Outputs[2];
	int32 OutputNum = 0;
	bool bEitherSand = false;
	EAstrosolItemId DisplayId = EAstrosolItemId::None;
	FString Blurb;
};

namespace AstrosolCraft
{
	inline constexpr int32 MaxRecipeInputs = 3;
	inline constexpr int32 MaxRecipeOutputs = 2;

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
		OutRecipe.InputNum = FMath::Min(Asset.Inputs.Num(), MaxRecipeInputs);
		for (int32 Index = 0; Index < OutRecipe.InputNum; ++Index)
		{
			OutRecipe.Inputs[Index].Key = Asset.Inputs[Index].PieceKey;
			OutRecipe.Inputs[Index].Count = Asset.Inputs[Index].Count;
			OutRecipe.Inputs[Index].Id = Content ? Content->ItemIdForKey(Asset.Inputs[Index].PieceKey) : EAstrosolItemId::None;
		}
		OutRecipe.OutputNum = FMath::Min(Asset.Outputs.Num(), MaxRecipeOutputs);
		for (int32 Index = 0; Index < OutRecipe.OutputNum; ++Index)
		{
			OutRecipe.Outputs[Index].Key = Asset.Outputs[Index].PieceKey;
			OutRecipe.Outputs[Index].Count = Asset.Outputs[Index].Count;
			OutRecipe.Outputs[Index].Id = Content ? Content->ItemIdForKey(Asset.Outputs[Index].PieceKey) : EAstrosolItemId::None;
		}
		OutRecipe.DisplayId = OutRecipe.OutputNum > 0 ? OutRecipe.Outputs[0].Id : EAstrosolItemId::None;
	}

	inline const FAstrosolCraftRecipe* FindRecipe(EAstrosolRecipeId Id)
	{
		static TArray<FAstrosolCraftRecipe> Cached;
		static bool bBuilt = false;
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		if (!Content)
		{
			return nullptr;
		}
		if (!bBuilt)
		{
			TArray<const UAstrosolRecipeDefinition*> Assets;
			Content->GetRecipeAssets(Assets);
			Cached.Reset();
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
			bBuilt = true;
		}
		for (const FAstrosolCraftRecipe& Recipe : Cached)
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
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		if (!Content)
		{
			return;
		}
		TArray<const UAstrosolRecipeDefinition*> Assets;
		Content->GetRecipeAssets(Assets);
		for (const UAstrosolRecipeDefinition* Asset : Assets)
		{
			if (Asset && CrafterCanUse(CrafterTier, Asset->Tier))
			{
				OutIds.Add(Content->RecipeIdForKey(Asset->PieceKey));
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
