#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"

struct FAstrosolCraftAmount
{
	EAstrosolItemId Id = EAstrosolItemId::None;
	int32 Count = 0;
};

struct FAstrosolCraftRecipe
{
	EAstrosolRecipeId Id = EAstrosolRecipeId::None;
	const TCHAR* Title = TEXT("");
	EAstrosolCraftTier Tier = EAstrosolCraftTier::Survival;
	float Seconds = 0.0f;
	FAstrosolCraftAmount Inputs[3];
	int32 InputNum = 0;
	FAstrosolCraftAmount Outputs[2];
	int32 OutputNum = 0;
	bool bEitherSand = false;
	EAstrosolItemId DisplayId = EAstrosolItemId::None;
	const TCHAR* Blurb = TEXT("");
};

namespace AstrosolCraft
{
	inline constexpr int32 MaxRecipeInputs = 3;
	inline constexpr int32 MaxRecipeOutputs = 2;

	inline const FAstrosolCraftRecipe* AllRecipes(int32& OutCount)
	{
		static const FAstrosolCraftRecipe Recipes[] = {
			{
				EAstrosolRecipeId::Water,
				TEXT("Water"),
				EAstrosolCraftTier::Survival,
				3.0f,
				{ { EAstrosolItemId::Ice, 2 } },
				1,
				{ { EAstrosolItemId::Water, 1 } },
				1,
				false,
				EAstrosolItemId::Water,
				TEXT("Melts ice into drinking water. Use the water to restore thirst.")
			},
			{
				EAstrosolRecipeId::OxygenHydrogen,
				TEXT("Oxygen and hydrogen"),
				EAstrosolCraftTier::Survival,
				3.0f,
				{ { EAstrosolItemId::Ice, 2 } },
				1,
				{ { EAstrosolItemId::Oxygen, 1 }, { EAstrosolItemId::Hydrogen, 1 } },
				2,
				false,
				EAstrosolItemId::Oxygen,
				TEXT("Splits ice into breathing oxygen and leftover hydrogen. Oxygen restores the suit tank.")
			},
			{
				EAstrosolRecipeId::RegolithSand,
				TEXT("Regolith sand"),
				EAstrosolCraftTier::Survival,
				5.0f,
				{ { EAstrosolItemId::Regolith, 2 } },
				1,
				{ { EAstrosolItemId::RegolithSand, 1 } },
				1,
				false,
				EAstrosolItemId::RegolithSand,
				TEXT("Grinds surface regolith into sand. The sand can be mixed with water to make electrolyte.")
			},
			{
				EAstrosolRecipeId::BasaltSand,
				TEXT("Basalt sand"),
				EAstrosolCraftTier::Survival,
				5.0f,
				{ { EAstrosolItemId::Basalt, 2 } },
				1,
				{ { EAstrosolItemId::BasaltSand, 1 } },
				1,
				false,
				EAstrosolItemId::BasaltSand,
				TEXT("Grinds basalt into sand. The sand can be mixed with water to make electrolyte.")
			},
			{
				EAstrosolRecipeId::CopperIngots,
				TEXT("Copper ingots"),
				EAstrosolCraftTier::Survival,
				10.0f,
				{ { EAstrosolItemId::CopperOre, 5 } },
				1,
				{ { EAstrosolItemId::CopperIngot, 2 } },
				1,
				false,
				EAstrosolItemId::CopperIngot,
				TEXT("Smelts copper ore into ingots. Copper ingots are used to craft the basic suit recharger.")
			},
			{
				EAstrosolRecipeId::IronIngots,
				TEXT("Iron ingots"),
				EAstrosolCraftTier::Survival,
				10.0f,
				{ { EAstrosolItemId::IronOre, 5 } },
				1,
				{ { EAstrosolItemId::IronIngot, 2 } },
				1,
				false,
				EAstrosolItemId::IronIngot,
				TEXT("Smelts iron ore into ingots. Iron ingots are used to craft the basic suit recharger.")
			},
			{
				EAstrosolRecipeId::AluminumIngots,
				TEXT("Aluminum ingots"),
				EAstrosolCraftTier::Survival,
				10.0f,
				{ { EAstrosolItemId::Bauxite, 5 } },
				1,
				{ { EAstrosolItemId::AluminumIngot, 2 } },
				1,
				false,
				EAstrosolItemId::AluminumIngot,
				TEXT("Smelts bauxite into aluminum ingots. Aluminum is a light metal for later crafting.")
			},
			{
				EAstrosolRecipeId::Electrolyte,
				TEXT("Electrolyte"),
				EAstrosolCraftTier::Survival,
				3.0f,
				{ { EAstrosolItemId::Water, 1 } },
				1,
				{ { EAstrosolItemId::Electrolyte, 1 } },
				1,
				true,
				EAstrosolItemId::Electrolyte,
				TEXT("Mixes water with either sand to make electrolyte. Electrolyte is used to craft the basic suit recharger.")
			},
			{
				EAstrosolRecipeId::BasicSuitRecharger,
				TEXT("Basic suit recharger"),
				EAstrosolCraftTier::Survival,
				8.0f,
				{
					{ EAstrosolItemId::CopperIngot, 2 },
					{ EAstrosolItemId::IronIngot, 1 },
					{ EAstrosolItemId::Electrolyte, 1 }
				},
				3,
				{ { EAstrosolItemId::Recharger, 1 } },
				1,
				false,
				EAstrosolItemId::Recharger,
				TEXT("Builds a charged cell from copper, iron, and electrolyte. Use the recharger to restore suit energy.")
			}
		};

		OutCount = UE_ARRAY_COUNT(Recipes);
		return Recipes;
	}

	inline const FAstrosolCraftRecipe* FindRecipe(EAstrosolRecipeId Id)
	{
		int32 Count = 0;
		const FAstrosolCraftRecipe* Recipes = AllRecipes(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Recipes[Index].Id == Id)
			{
				return &Recipes[Index];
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
		int32 Count = 0;
		const FAstrosolCraftRecipe* Recipes = AllRecipes(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (CrafterCanUse(CrafterTier, Recipes[Index].Tier))
			{
				OutIds.Add(Recipes[Index].Id);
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
		if (Recipe.bEitherSand)
		{
			if (!Line.IsEmpty())
			{
				Line += TEXT(", ");
			}
			Line += TEXT("1 regolith sand or basalt sand");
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
