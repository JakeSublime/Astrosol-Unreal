#include "AstrosolContentSeed.h"

#include "AstrosolConsumableDefinition.h"
#include "AstrosolEquipmentDefinition.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolRecipeDefinition.h"
#include "AstrosolVoxelDefinition.h"
#include "Misc/Paths.h"

namespace AstrosolContentSeed
{
	FName Key(const TCHAR* Name)
	{
		return FName(Name);
	}

	FAstrosolRecipeAmount Amount(const TCHAR* PieceKey, int32 Count)
	{
		FAstrosolRecipeAmount Row;
		Row.PieceKey = FName(PieceKey);
		Row.Count = Count;
		return Row;
	}

	UAstrosolVoxelDefinition* NewVoxel(
		UObject* Outer,
		const TCHAR* PieceKey,
		const TCHAR* Name,
		const TCHAR* Blurb,
		const TCHAR* Picture,
		const TCHAR* Kind,
		bool bPlaceable,
		float MineSeconds,
		bool bRadioactive,
		bool bVolatile,
		const TCHAR* YieldItem)
	{
		UAstrosolVoxelDefinition* Voxel = NewObject<UAstrosolVoxelDefinition>(Outer, NAME_None, RF_Transient);
		if (!Voxel)
		{
			return nullptr;
		}
		Voxel->PieceKey = FName(PieceKey);
		Voxel->Name = Name;
		Voxel->Blurb = Blurb;
		Voxel->Picture = Picture;
		Voxel->Kind = FName(Kind);
		Voxel->bPlaceable = bPlaceable;
		Voxel->MineSeconds = MineSeconds;
		Voxel->bRadioactive = bRadioactive;
		Voxel->bVolatile = bVolatile;
		Voxel->YieldItem = YieldItem && YieldItem[0] != 0 ? FName(YieldItem) : NAME_None;
		return Voxel;
	}

	UAstrosolItemDefinition* NewItem(
		UObject* Outer,
		const TCHAR* PieceKey,
		const TCHAR* Name,
		const TCHAR* Blurb,
		const TCHAR* Picture,
		const TCHAR* Model)
	{
		UAstrosolItemDefinition* Item = NewObject<UAstrosolItemDefinition>(Outer, NAME_None, RF_Transient);
		if (!Item)
		{
			return nullptr;
		}
		Item->PieceKey = FName(PieceKey);
		Item->Name = Name;
		Item->Blurb = Blurb;
		Item->Picture = Picture;
		Item->Model = Model;
		Item->bPlaceable = false;
		return Item;
	}

	UAstrosolConsumableDefinition* NewConsumable(
		UObject* Outer,
		const TCHAR* PieceKey,
		const TCHAR* Name,
		const TCHAR* Blurb,
		const TCHAR* Picture,
		const TCHAR* Model,
		const TCHAR* UseKind,
		float RestoreAmount)
	{
		UAstrosolConsumableDefinition* Item = NewObject<UAstrosolConsumableDefinition>(Outer, NAME_None, RF_Transient);
		if (!Item)
		{
			return nullptr;
		}
		Item->PieceKey = FName(PieceKey);
		Item->Name = Name;
		Item->Blurb = Blurb;
		Item->Picture = Picture;
		Item->Model = Model;
		Item->bPlaceable = false;
		Item->UseKind = FName(UseKind);
		Item->RestoreAmount = RestoreAmount;
		return Item;
	}

	UAstrosolEquipmentDefinition* NewEquipment(
		UObject* Outer,
		const TCHAR* PieceKey,
		const TCHAR* Name,
		const TCHAR* Blurb,
		const TCHAR* Picture,
		const TCHAR* Slot,
		float ConverterMultiplier,
		float SuitInsulation,
		float SuitRadiationResistance)
	{
		UAstrosolEquipmentDefinition* Piece = NewObject<UAstrosolEquipmentDefinition>(Outer, NAME_None, RF_Transient);
		if (!Piece)
		{
			return nullptr;
		}
		Piece->PieceKey = FName(PieceKey);
		Piece->Name = Name;
		Piece->Blurb = Blurb;
		Piece->Picture = Picture;
		Piece->Slot = FName(Slot);
		Piece->ConverterMultiplier = ConverterMultiplier;
		Piece->SuitInsulation = SuitInsulation;
		Piece->SuitRadiationResistance = SuitRadiationResistance;
		return Piece;
	}

	UAstrosolRecipeDefinition* NewRecipe(
		UObject* Outer,
		const TCHAR* PieceKey,
		const TCHAR* Title,
		const TCHAR* Blurb,
		const TCHAR* Picture,
		float Seconds,
		const TArray<FAstrosolRecipeAmount>& Inputs,
		const TArray<FAstrosolRecipeAmount>& Outputs)
	{
		UAstrosolRecipeDefinition* Recipe = NewObject<UAstrosolRecipeDefinition>(Outer, NAME_None, RF_Transient);
		if (!Recipe)
		{
			return nullptr;
		}
		Recipe->PieceKey = FName(PieceKey);
		Recipe->Title = Title;
		Recipe->Blurb = Blurb;
		Recipe->Picture = Picture;
		Recipe->Station = FName(TEXT("suit"));
		Recipe->Tier = EAstrosolCraftTier::Survival;
		Recipe->Seconds = Seconds;
		Recipe->Inputs = Inputs;
		Recipe->Outputs = Outputs;
		return Recipe;
	}

	void ExpectedVoxelKeys(TArray<FName>& OutKeys)
	{
		OutKeys = {
			Key(TEXT("astrosol:air")),
			Key(TEXT("astrosol:regolith")),
			Key(TEXT("astrosol:basalt")),
			Key(TEXT("astrosol:ice")),
			Key(TEXT("astrosol:iron_ore")),
			Key(TEXT("astrosol:copper_ore")),
			Key(TEXT("astrosol:bauxite")),
			Key(TEXT("astrosol:gold_ore")),
			Key(TEXT("astrosol:uraninite")),
			Key(TEXT("astrosol:ilmenite")),
			Key(TEXT("astrosol:silica")),
			Key(TEXT("astrosol:nickel_ore")),
			Key(TEXT("astrosol:crystal")),
			Key(TEXT("astrosol:gabbro")),
			Key(TEXT("astrosol:peridotite")),
			Key(TEXT("astrosol:bedrock")),
			Key(TEXT("astrosol:breccia")),
			Key(TEXT("astrosol:dark_basalt")),
			Key(TEXT("astrosol:norite")),
			Key(TEXT("astrosol:pyroxenite")),
			Key(TEXT("astrosol:hot_peridotite")),
			Key(TEXT("astrosol:cristobalite")),
			Key(TEXT("astrosol:native_iron")),
			Key(TEXT("astrosol:native_copper")),
			Key(TEXT("astrosol:anorthite")),
			Key(TEXT("astrosol:troilite")),
			Key(TEXT("astrosol:taenite")),
			Key(TEXT("astrosol:chromite")),
			Key(TEXT("astrosol:thorite")),
			Key(TEXT("astrosol:merrillite")),
			Key(TEXT("astrosol:olivine")),
			Key(TEXT("astrosol:diamond")),
			Key(TEXT("astrosol:zircon")),
			Key(TEXT("astrosol:wolframite"))
		};
	}

	void ExpectedItemKeys(TArray<FName>& OutKeys)
	{
		OutKeys = {
			Key(TEXT("astrosol:regolith_sand")),
			Key(TEXT("astrosol:basalt_sand")),
			Key(TEXT("astrosol:copper_ingot")),
			Key(TEXT("astrosol:iron_ingot")),
			Key(TEXT("astrosol:aluminum_ingot")),
			Key(TEXT("astrosol:electrolyte")),
			Key(TEXT("astrosol:rock"))
		};
	}

	void ExpectedConsumableKeys(TArray<FName>& OutKeys)
	{
		OutKeys = {
			Key(TEXT("astrosol:water")),
			Key(TEXT("astrosol:oxygen")),
			Key(TEXT("astrosol:basic_suit_recharger")),
			Key(TEXT("astrosol:emergency_ration")),
			Key(TEXT("astrosol:med_kit")),
			Key(TEXT("astrosol:suit_repair_kit")),
			Key(TEXT("astrosol:hydrogen"))
		};
	}

	void ExpectedEquipmentKeys(TArray<FName>& OutKeys)
	{
		OutKeys = {
			Key(TEXT("astrosol:survival_suit")),
			Key(TEXT("astrosol:survival_matter_converter"))
		};
	}

	void ExpectedRecipeKeys(TArray<FName>& OutKeys)
	{
		OutKeys = {
			Key(TEXT("astrosol:water")),
			Key(TEXT("astrosol:oxygen_and_hydrogen")),
			Key(TEXT("astrosol:regolith_sand")),
			Key(TEXT("astrosol:basalt_sand")),
			Key(TEXT("astrosol:copper_ingots")),
			Key(TEXT("astrosol:iron_ingots")),
			Key(TEXT("astrosol:aluminum_ingots")),
			Key(TEXT("astrosol:electrolyte_from_regolith_sand")),
			Key(TEXT("astrosol:electrolyte_from_basalt_sand")),
			Key(TEXT("astrosol:basic_suit_recharger"))
		};
	}

	UAstrosolVoxelDefinition* MakeVoxel(UObject* Outer, FName PieceKey)
	{
		const FString KeyString = PieceKey.ToString();
		if (KeyString == TEXT("astrosol:air"))
		{
			return NewVoxel(Outer, TEXT("astrosol:air"), TEXT("Air"), TEXT("Empty space. It is not a material you can carry or place."), TEXT(""), TEXT("air"), false, 0.0f, false, false, TEXT(""));
		}
		if (KeyString == TEXT("astrosol:regolith"))
		{
			return NewVoxel(Outer, TEXT("astrosol:regolith"), TEXT("Regolith"), TEXT("Loose surface dust. Use it for cover, or grind it into sand."), TEXT("assets/art/voxels/regolith/regolith.png"), TEXT("host"), true, 2.0f, false, false, TEXT("astrosol:regolith"));
		}
		if (KeyString == TEXT("astrosol:basalt"))
		{
			return NewVoxel(Outer, TEXT("astrosol:basalt"), TEXT("Basalt"), TEXT("The shallow host rock. Use it for structure, or grind it into sand."), TEXT("assets/art/voxels/basalt/basalt.png"), TEXT("host"), true, 4.0f, false, false, TEXT("astrosol:basalt"));
		}
		if (KeyString == TEXT("astrosol:ice"))
		{
			return NewVoxel(Outer, TEXT("astrosol:ice"), TEXT("Ice"), TEXT("Frozen water in the regolith. Craft it into water, or into oxygen and hydrogen."), TEXT("assets/art/voxels/ice/ice.png"), TEXT("ice"), true, 1.5f, false, true, TEXT("astrosol:ice"));
		}
		if (KeyString == TEXT("astrosol:iron_ore"))
		{
			return NewVoxel(Outer, TEXT("astrosol:iron_ore"), TEXT("Iron ore"), TEXT("A metal vein in the shallow crust. Smelt it into iron ingots."), TEXT("assets/art/voxels/native_iron/native_iron.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:iron_ore"));
		}
		if (KeyString == TEXT("astrosol:copper_ore"))
		{
			return NewVoxel(Outer, TEXT("astrosol:copper_ore"), TEXT("Copper ore"), TEXT("A metal vein in the shallow crust. Smelt it into copper ingots."), TEXT("assets/art/voxels/native_copper/native_copper.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:copper_ore"));
		}
		if (KeyString == TEXT("astrosol:bauxite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:bauxite"), TEXT("Bauxite"), TEXT("Aluminum ore in the middle crust. Smelt it into aluminum ingots."), TEXT("assets/art/voxels/anorthite/anorthite.png"), TEXT("ore"), true, 5.0f, false, false, TEXT("astrosol:bauxite"));
		}
		if (KeyString == TEXT("astrosol:gold_ore"))
		{
			return NewVoxel(Outer, TEXT("astrosol:gold_ore"), TEXT("Gold ore"), TEXT("A deep conductive metal. Spend it carefully."), TEXT("assets/art/voxels/native_gold/native_gold.png"), TEXT("ore"), true, 8.0f, false, false, TEXT("astrosol:gold_ore"));
		}
		if (KeyString == TEXT("astrosol:uraninite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:uraninite"), TEXT("Uraninite"), TEXT("A deep radioactive ore. Keep exposure short. It can feed an RTG later."), TEXT("assets/art/voxels/zircon/zircon.png"), TEXT("ore"), true, 8.0f, true, false, TEXT("astrosol:uraninite"));
		}
		if (KeyString == TEXT("astrosol:ilmenite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:ilmenite"), TEXT("Ilmenite"), TEXT("A titanium-bearing ore in the middle crust. Keep it for later alloy work."), TEXT("assets/art/voxels/ilmenite/ilmenite.png"), TEXT("ore"), true, 6.0f, false, false, TEXT("astrosol:ilmenite"));
		}
		if (KeyString == TEXT("astrosol:silica"))
		{
			return NewVoxel(Outer, TEXT("astrosol:silica"), TEXT("Silica"), TEXT("A pale mineral in the shallow crust. Feedstock for glass and optics."), TEXT("assets/art/voxels/cristobalite/cristobalite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:silica"));
		}
		if (KeyString == TEXT("astrosol:nickel_ore"))
		{
			return NewVoxel(Outer, TEXT("astrosol:nickel_ore"), TEXT("Nickel ore"), TEXT("An alloy metal in the middle crust. Keep it for suit work."), TEXT("assets/art/voxels/taenite/taenite.png"), TEXT("ore"), true, 6.0f, false, false, TEXT("astrosol:nickel_ore"));
		}
		if (KeyString == TEXT("astrosol:crystal"))
		{
			return NewVoxel(Outer, TEXT("astrosol:crystal"), TEXT("Crystal"), TEXT("A deep, high-value mineral. Keep it intact."), TEXT("assets/art/voxels/diamond/diamond.png"), TEXT("ore"), true, 7.0f, false, false, TEXT("astrosol:crystal"));
		}
		if (KeyString == TEXT("astrosol:gabbro"))
		{
			return NewVoxel(Outer, TEXT("astrosol:gabbro"), TEXT("Gabbro"), TEXT("The middle host rock. Use it for structure."), TEXT("assets/art/voxels/gabbro/gabbro.png"), TEXT("host"), true, 6.0f, false, false, TEXT("astrosol:gabbro"));
		}
		if (KeyString == TEXT("astrosol:peridotite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:peridotite"), TEXT("Peridotite"), TEXT("The deep host rock. Use it for structure."), TEXT("assets/art/voxels/peridotite/peridotite.png"), TEXT("host"), true, 8.0f, false, false, TEXT("astrosol:peridotite"));
		}
		if (KeyString == TEXT("astrosol:bedrock"))
		{
			return NewVoxel(Outer, TEXT("astrosol:bedrock"), TEXT("Bedrock"), TEXT("The floor of the column. It cannot be mined or placed."), TEXT("assets/art/voxels/bedrock/bedrock.png"), TEXT("bedrock"), false, 0.0f, false, false, TEXT(""));
		}
		if (KeyString == TEXT("astrosol:breccia"))
		{
			return NewVoxel(Outer, TEXT("astrosol:breccia"), TEXT("Breccia"), TEXT("Impact-welded broken rock. Use it for structure."), TEXT("assets/art/voxels/breccia/breccia.png"), TEXT("host"), true, 4.0f, false, false, TEXT("astrosol:breccia"));
		}
		if (KeyString == TEXT("astrosol:dark_basalt"))
		{
			return NewVoxel(Outer, TEXT("astrosol:dark_basalt"), TEXT("Dark basalt"), TEXT("The dark basalt host rock. Use it for structure."), TEXT("assets/art/voxels/dark_basalt/dark_basalt.png"), TEXT("host"), true, 4.0f, false, false, TEXT("astrosol:dark_basalt"));
		}
		if (KeyString == TEXT("astrosol:norite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:norite"), TEXT("Norite"), TEXT("The norite host rock. Use it for structure."), TEXT("assets/art/voxels/norite/norite.png"), TEXT("host"), true, 6.0f, false, false, TEXT("astrosol:norite"));
		}
		if (KeyString == TEXT("astrosol:pyroxenite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:pyroxenite"), TEXT("Pyroxenite"), TEXT("The pyroxenite host rock. Use it for structure."), TEXT("assets/art/voxels/pyroxenite/pyroxenite.png"), TEXT("host"), true, 6.0f, false, false, TEXT("astrosol:pyroxenite"));
		}
		if (KeyString == TEXT("astrosol:hot_peridotite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:hot_peridotite"), TEXT("Hot peridotite"), TEXT("The hot peridotite host rock. Strange and alien. Use it for structure."), TEXT("assets/art/voxels/hot_peridotite/hot_peridotite.png"), TEXT("host"), true, 8.0f, false, false, TEXT("astrosol:hot_peridotite"));
		}
		if (KeyString == TEXT("astrosol:cristobalite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:cristobalite"), TEXT("Cristobalite"), TEXT("A silicon mineral in breccia. Feedstock for glass and optics."), TEXT("assets/art/voxels/cristobalite/cristobalite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:cristobalite"));
		}
		if (KeyString == TEXT("astrosol:native_iron"))
		{
			return NewVoxel(Outer, TEXT("astrosol:native_iron"), TEXT("Native iron"), TEXT("Iron metal in breccia. Smelt it into iron ingots."), TEXT("assets/art/voxels/native_iron/native_iron.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:native_iron"));
		}
		if (KeyString == TEXT("astrosol:native_copper"))
		{
			return NewVoxel(Outer, TEXT("astrosol:native_copper"), TEXT("Native copper"), TEXT("Copper metal in breccia. Smelt it into copper ingots."), TEXT("assets/art/voxels/native_copper/native_copper.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:native_copper"));
		}
		if (KeyString == TEXT("astrosol:anorthite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:anorthite"), TEXT("Anorthite"), TEXT("Aluminum ore in basalt. Smelt it into aluminum ingots."), TEXT("assets/art/voxels/anorthite/anorthite.png"), TEXT("ore"), true, 5.0f, false, false, TEXT("astrosol:anorthite"));
		}
		if (KeyString == TEXT("astrosol:troilite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:troilite"), TEXT("Troilite"), TEXT("A sulfur ore in basalt. Keep it for later work."), TEXT("assets/art/voxels/troilite/troilite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:troilite"));
		}
		if (KeyString == TEXT("astrosol:taenite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:taenite"), TEXT("Taenite"), TEXT("A nickel-iron metal in gabbro. Keep it for suit work."), TEXT("assets/art/voxels/taenite/taenite.png"), TEXT("ore"), true, 6.0f, false, false, TEXT("astrosol:taenite"));
		}
		if (KeyString == TEXT("astrosol:chromite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:chromite"), TEXT("Chromite"), TEXT("A chromium ore in gabbro. Chromium hardens gear."), TEXT("assets/art/voxels/chromite/chromite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:chromite"));
		}
		if (KeyString == TEXT("astrosol:thorite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:thorite"), TEXT("Thorite"), TEXT("A radioactive thorium ore in gabbro. Keep exposure short. It can feed an RTG later."), TEXT("assets/art/voxels/thorite/thorite.png"), TEXT("ore"), true, 3.0f, true, false, TEXT("astrosol:thorite"));
		}
		if (KeyString == TEXT("astrosol:merrillite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:merrillite"), TEXT("Merrillite"), TEXT("A rare-earth ore in norite. Rare earths are refined from it later."), TEXT("assets/art/voxels/merrillite/merrillite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:merrillite"));
		}
		if (KeyString == TEXT("astrosol:olivine"))
		{
			return NewVoxel(Outer, TEXT("astrosol:olivine"), TEXT("Olivine"), TEXT("A magnesium mineral in pyroxenite. Keep it for later work."), TEXT("assets/art/voxels/olivine/olivine.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:olivine"));
		}
		if (KeyString == TEXT("astrosol:diamond"))
		{
			return NewVoxel(Outer, TEXT("astrosol:diamond"), TEXT("Diamond"), TEXT("A deep, high-value mineral. Keep it intact."), TEXT("assets/art/voxels/diamond/diamond.png"), TEXT("ore"), true, 7.0f, false, false, TEXT("astrosol:diamond"));
		}
		if (KeyString == TEXT("astrosol:zircon"))
		{
			return NewVoxel(Outer, TEXT("astrosol:zircon"), TEXT("Zircon"), TEXT("A radioactive uranium ore in pyroxenite. Keep exposure short. It can feed an RTG later."), TEXT("assets/art/voxels/zircon/zircon.png"), TEXT("ore"), true, 8.0f, true, false, TEXT("astrosol:zircon"));
		}
		if (KeyString == TEXT("astrosol:wolframite"))
		{
			return NewVoxel(Outer, TEXT("astrosol:wolframite"), TEXT("Wolframite"), TEXT("A tungsten ore in peridotite. The Moon has no common tungsten ore, so the Earth name stays."), TEXT("assets/art/voxels/wolframite/wolframite.png"), TEXT("ore"), true, 3.0f, false, false, TEXT("astrosol:wolframite"));
		}
		return nullptr;
	}

	UAstrosolItemDefinition* MakeItem(UObject* Outer, FName PieceKey)
	{
		const FString KeyString = PieceKey.ToString();
		if (KeyString == TEXT("astrosol:regolith_sand"))
		{
			return NewItem(Outer, TEXT("astrosol:regolith_sand"), TEXT("Regolith sand"), TEXT("Ground regolith. Combine it with water to make electrolyte."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_RegolithSand.T_Icon_RegolithSand"), TEXT("res://assets/art/items/sands/regolith_sand/regolith_sand.glb"));
		}
		if (KeyString == TEXT("astrosol:basalt_sand"))
		{
			return NewItem(Outer, TEXT("astrosol:basalt_sand"), TEXT("Basalt sand"), TEXT("Ground basalt. Combine it with water to make electrolyte."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasaltSand.T_Icon_BasaltSand"), TEXT("res://assets/art/items/sands/basalt_sand/basalt_sand.glb"));
		}
		if (KeyString == TEXT("astrosol:copper_ingot"))
		{
			return NewItem(Outer, TEXT("astrosol:copper_ingot"), TEXT("Copper ingot"), TEXT("Smelted copper. Used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_CopperIngot.T_Icon_CopperIngot"), TEXT("res://assets/art/items/ingots/copper_ingot/copper_ingot.glb"));
		}
		if (KeyString == TEXT("astrosol:iron_ingot"))
		{
			return NewItem(Outer, TEXT("astrosol:iron_ingot"), TEXT("Iron ingot"), TEXT("Smelted iron. Used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_IronIngot.T_Icon_IronIngot"), TEXT("res://assets/art/items/ingots/iron_ingot/iron_ingot.glb"));
		}
		if (KeyString == TEXT("astrosol:aluminum_ingot"))
		{
			return NewItem(Outer, TEXT("astrosol:aluminum_ingot"), TEXT("Aluminum ingot"), TEXT("Smelted aluminum. A light metal for later crafting."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_AluminumIngot.T_Icon_AluminumIngot"), TEXT("res://assets/art/items/ingots/aluminum_ingot/aluminum_ingot.glb"));
		}
		if (KeyString == TEXT("astrosol:electrolyte"))
		{
			return NewItem(Outer, TEXT("astrosol:electrolyte"), TEXT("Electrolyte"), TEXT("A suit-craft chemical. Used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Electrolyte.T_Icon_Electrolyte"), TEXT("res://assets/art/items/supplies/electrolyte/electrolyte.glb"));
		}
		if (KeyString == TEXT("astrosol:rock"))
		{
			return NewItem(Outer, TEXT("astrosol:rock"), TEXT("Rock"), TEXT("A loose rock gathered from the surface. It has no crafting use yet."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Rock.T_Icon_Rock"), TEXT("res://assets/art/terrain/surface_rocks/meshes/moon_rock_basalt_lump.glb"));
		}
		return nullptr;
	}

	UAstrosolConsumableDefinition* MakeConsumable(UObject* Outer, FName PieceKey)
	{
		const FString KeyString = PieceKey.ToString();
		if (KeyString == TEXT("astrosol:water"))
		{
			return NewConsumable(Outer, TEXT("astrosol:water"), TEXT("Water"), TEXT("Drinking water. Use it to restore thirst."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Water.T_Icon_Water"), TEXT("res://assets/art/items/supplies/water/water.glb"), TEXT("thirst"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:hydrogen"))
		{
			return NewConsumable(Outer, TEXT("astrosol:hydrogen"), TEXT("Hydrogen"), TEXT("Jump jet fuel. Use it to refill the suit hydrogen tank."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Hydrogen.T_Icon_Hydrogen"), TEXT("res://assets/art/items/rechargers/hydrogen/hydrogen.glb"), TEXT("hydrogen"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:oxygen"))
		{
			return NewConsumable(Outer, TEXT("astrosol:oxygen"), TEXT("Oxygen"), TEXT("Breathing gas. Use it to restore oxygen."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Oxygen.T_Icon_Oxygen"), TEXT("res://assets/art/items/rechargers/oxygen/oxygen.glb"), TEXT("oxygen"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:basic_suit_recharger"))
		{
			return NewConsumable(Outer, TEXT("astrosol:basic_suit_recharger"), TEXT("Basic suit recharger"), TEXT("A charged cell for the suit. Use it to restore suit energy."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasicSuitRecharger.T_Icon_BasicSuitRecharger"), TEXT("res://assets/art/items/rechargers/basic_suit_recharger/basic_suit_recharger.glb"), TEXT("energy"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:emergency_ration"))
		{
			return NewConsumable(Outer, TEXT("astrosol:emergency_ration"), TEXT("Emergency ration"), TEXT("Food. Use it to restore hunger. Nothing crafts it yet."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_EmergencyRation.T_Icon_EmergencyRation"), TEXT("res://assets/art/items/supplies/emergency_ration/emergency_ration.glb"), TEXT("hunger"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:med_kit"))
		{
			return NewConsumable(Outer, TEXT("astrosol:med_kit"), TEXT("Med kit"), TEXT("Medical kit. Use it to restore health. Nothing crafts it yet."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_MedKit.T_Icon_MedKit"), TEXT("res://assets/art/items/supplies/med_kit/med_kit.glb"), TEXT("health"), 40.0f);
		}
		if (KeyString == TEXT("astrosol:suit_repair_kit"))
		{
			return NewConsumable(Outer, TEXT("astrosol:suit_repair_kit"), TEXT("Suit repair kit"), TEXT("Restores suit integrity. Nothing crafts it yet."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_SuitRepairKit.T_Icon_SuitRepairKit"), TEXT("res://assets/art/items/rechargers/suit_repair_kit/suit_repair_kit.glb"), TEXT("suit_integrity"), 40.0f);
		}
		return nullptr;
	}

	UAstrosolEquipmentDefinition* MakeEquipment(UObject* Outer, FName PieceKey)
	{
		const FString KeyString = PieceKey.ToString();
		if (KeyString == TEXT("astrosol:survival_suit"))
		{
			UAstrosolEquipmentDefinition* Suit = NewEquipment(Outer, TEXT("astrosol:survival_suit"), TEXT("Survival suit"), TEXT("The suit you start in. Only a suit fits the suit slot."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Suit.T_Icon_Suit"), TEXT("suit"), 1.0f, 0.0f, 0.0f);
			if (Suit)
			{
				Suit->JetBurnSeconds = 2.0f;
				Suit->JetThrust = 9.0f;
				Suit->JetMaxClimbSpeed = 4.0f;
				Suit->HydrogenTankSeconds = 60.0f;
			}
			return Suit;
		}
		if (KeyString == TEXT("astrosol:survival_matter_converter"))
		{
			return NewEquipment(Outer, TEXT("astrosol:survival_matter_converter"), TEXT("Survival matter converter"), TEXT("A short plasma tool. Mine and place need it in the tool slot. This one cuts at normal speed."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_MatterConverter.T_Icon_MatterConverter"), TEXT("tool"), 1.0f, 0.0f, 0.0f);
		}
		return nullptr;
	}

	UAstrosolRecipeDefinition* MakeRecipe(UObject* Outer, FName PieceKey)
	{
		const FString KeyString = PieceKey.ToString();
		if (KeyString == TEXT("astrosol:water"))
		{
			return NewRecipe(Outer, TEXT("astrosol:water"), TEXT("Water"), TEXT("Melts ice into drinking water. Use the water to restore thirst."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Water.T_Icon_Water"), 3.0f, { Amount(TEXT("astrosol:ice"), 2) }, { Amount(TEXT("astrosol:water"), 1) });
		}
		if (KeyString == TEXT("astrosol:oxygen_and_hydrogen"))
		{
			return NewRecipe(Outer, TEXT("astrosol:oxygen_and_hydrogen"), TEXT("Oxygen and hydrogen"), TEXT("Splits ice into breathing oxygen and hydrogen. Oxygen restores the suit tank and hydrogen fuels the jump jet."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Oxygen.T_Icon_Oxygen"), 3.0f, { Amount(TEXT("astrosol:ice"), 2) }, { Amount(TEXT("astrosol:oxygen"), 1), Amount(TEXT("astrosol:hydrogen"), 1) });
		}
		if (KeyString == TEXT("astrosol:regolith_sand"))
		{
			return NewRecipe(Outer, TEXT("astrosol:regolith_sand"), TEXT("Regolith sand"), TEXT("Grinds surface regolith into sand. The sand can be mixed with water to make electrolyte."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_RegolithSand.T_Icon_RegolithSand"), 5.0f, { Amount(TEXT("astrosol:regolith"), 2) }, { Amount(TEXT("astrosol:regolith_sand"), 1) });
		}
		if (KeyString == TEXT("astrosol:basalt_sand"))
		{
			return NewRecipe(Outer, TEXT("astrosol:basalt_sand"), TEXT("Basalt sand"), TEXT("Grinds basalt into sand. The sand can be mixed with water to make electrolyte."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasaltSand.T_Icon_BasaltSand"), 5.0f, { Amount(TEXT("astrosol:basalt"), 2) }, { Amount(TEXT("astrosol:basalt_sand"), 1) });
		}
		if (KeyString == TEXT("astrosol:copper_ingots"))
		{
			return NewRecipe(Outer, TEXT("astrosol:copper_ingots"), TEXT("Copper ingots"), TEXT("Smelts native copper into ingots. Copper ingots are used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_CopperIngot.T_Icon_CopperIngot"), 10.0f, { Amount(TEXT("astrosol:native_copper"), 5) }, { Amount(TEXT("astrosol:copper_ingot"), 2) });
		}
		if (KeyString == TEXT("astrosol:iron_ingots"))
		{
			return NewRecipe(Outer, TEXT("astrosol:iron_ingots"), TEXT("Iron ingots"), TEXT("Smelts native iron into ingots. Iron ingots are used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_IronIngot.T_Icon_IronIngot"), 10.0f, { Amount(TEXT("astrosol:native_iron"), 5) }, { Amount(TEXT("astrosol:iron_ingot"), 2) });
		}
		if (KeyString == TEXT("astrosol:aluminum_ingots"))
		{
			return NewRecipe(Outer, TEXT("astrosol:aluminum_ingots"), TEXT("Aluminum ingots"), TEXT("Smelts anorthite into aluminum ingots. Aluminum is a light metal for later crafting."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_AluminumIngot.T_Icon_AluminumIngot"), 10.0f, { Amount(TEXT("astrosol:anorthite"), 5) }, { Amount(TEXT("astrosol:aluminum_ingot"), 2) });
		}
		if (KeyString == TEXT("astrosol:electrolyte_from_regolith_sand"))
		{
			return NewRecipe(Outer, TEXT("astrosol:electrolyte_from_regolith_sand"), TEXT("Electrolyte from regolith sand"), TEXT("Mixes water with regolith sand to make electrolyte. Electrolyte is used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Electrolyte.T_Icon_Electrolyte"), 3.0f, { Amount(TEXT("astrosol:regolith_sand"), 1), Amount(TEXT("astrosol:water"), 1) }, { Amount(TEXT("astrosol:electrolyte"), 1) });
		}
		if (KeyString == TEXT("astrosol:electrolyte_from_basalt_sand"))
		{
			return NewRecipe(Outer, TEXT("astrosol:electrolyte_from_basalt_sand"), TEXT("Electrolyte from basalt sand"), TEXT("Mixes water with basalt sand to make electrolyte. Electrolyte is used to craft the basic suit recharger."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_Electrolyte.T_Icon_Electrolyte"), 3.0f, { Amount(TEXT("astrosol:basalt_sand"), 1), Amount(TEXT("astrosol:water"), 1) }, { Amount(TEXT("astrosol:electrolyte"), 1) });
		}
		if (KeyString == TEXT("astrosol:basic_suit_recharger"))
		{
			return NewRecipe(Outer, TEXT("astrosol:basic_suit_recharger"), TEXT("Basic suit recharger"), TEXT("Builds a charged cell from copper, iron, and electrolyte. Use the recharger to restore suit energy."), TEXT("/Game/Astrosol/UI/Icons/T_Icon_BasicSuitRecharger.T_Icon_BasicSuitRecharger"), 8.0f, { Amount(TEXT("astrosol:copper_ingot"), 2), Amount(TEXT("astrosol:iron_ingot"), 1), Amount(TEXT("astrosol:electrolyte"), 1) }, { Amount(TEXT("astrosol:basic_suit_recharger"), 1) });
		}
		return nullptr;
	}

	FString AssetPathFor(const TCHAR* Folder, FName PieceKey)
	{
		FString Short = PieceKey.ToString();
		Short.ReplaceInline(TEXT("astrosol:"), TEXT(""));
		const FString AssetName = FString::Printf(TEXT("DA_%s"), *Short);
		return FString::Printf(TEXT("/Game/Astrosol/Content/%s/%s.%s"), Folder, *AssetName, *AssetName);
	}

	FString JsonPathFor(const TCHAR* Folder, FName PieceKey)
	{
		FString Short = PieceKey.ToString();
		Short.ReplaceInline(TEXT("astrosol:"), TEXT(""));
		const FString FileName = Short + TEXT(".json");
		const FString AssetsPath = FPaths::ProjectDir() / TEXT("assets/content") / Folder / FileName;
		if (FPaths::FileExists(AssetsPath))
		{
			return AssetsPath;
		}

		const FString ContentPath = FPaths::ProjectContentDir() / TEXT("Astrosol/Content") / Folder / FileName;
		if (FPaths::FileExists(ContentPath))
		{
			return ContentPath;
		}

		return AssetsPath;
	}
}
