#include "AstrosolContentRegistry.h"

#include "Astrosol.h"
#include "AstrosolConsumableDefinition.h"
#include "AstrosolContentSeed.h"
#include "AstrosolEquipmentDefinition.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolRecipeDefinition.h"
#include "AstrosolVoxelDefinition.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

namespace AstrosolContentRegistryPrivate
{
	UAstrosolContentRegistry* GRegistry = nullptr;

	FString ShortName(FName PieceKey)
	{
		FString Short = PieceKey.ToString();
		Short.ReplaceInline(TEXT("astrosol:"), TEXT(""));
		return Short;
	}

	bool ReadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& OutObject)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			return false;
		}

		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, OutObject) && OutObject.IsValid();
	}

	FString JsonString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, const FString& Fallback = FString())
	{
		FString Value;
		return Object.IsValid() && Object->TryGetStringField(Field, Value) ? Value : Fallback;
	}

	bool JsonBool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool Fallback = false)
	{
		bool Value = Fallback;
		if (Object.IsValid())
		{
			Object->TryGetBoolField(Field, Value);
		}
		return Value;
	}

	double JsonNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Fallback = 0.0)
	{
		double Value = Fallback;
		if (Object.IsValid())
		{
			Object->TryGetNumberField(Field, Value);
		}
		return Value;
	}

	void ReadAmounts(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, TArray<FAstrosolRecipeAmount>& OutAmounts)
	{
		OutAmounts.Reset();
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!Object.IsValid() || !Object->TryGetArrayField(Field, Rows) || !Rows)
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& RowValue : *Rows)
		{
			const TSharedPtr<FJsonObject> Row = RowValue.IsValid() ? RowValue->AsObject() : nullptr;
			if (!Row.IsValid())
			{
				continue;
			}
			FAstrosolRecipeAmount Amount;
			Amount.PieceKey = FName(*JsonString(Row, TEXT("key")));
			Amount.Count = static_cast<int32>(JsonNumber(Row, TEXT("count"), 0.0));
			if (!Amount.PieceKey.IsNone() && Amount.Count > 0)
			{
				OutAmounts.Add(Amount);
			}
		}
	}

	UAstrosolVoxelDefinition* VoxelFromJson(UObject* Outer, FName PieceKey, const TSharedPtr<FJsonObject>& Object)
	{
		UAstrosolVoxelDefinition* Voxel = NewObject<UAstrosolVoxelDefinition>(Outer, NAME_None, RF_Transient);
		if (!Voxel)
		{
			return nullptr;
		}
		Voxel->PieceKey = PieceKey;
		Voxel->Name = JsonString(Object, TEXT("name"));
		Voxel->Blurb = JsonString(Object, TEXT("blurb"));
		Voxel->Picture = JsonString(Object, TEXT("unreal_icon"), JsonString(Object, TEXT("picture")));
		Voxel->Kind = FName(*JsonString(Object, TEXT("kind")));
		Voxel->bPlaceable = JsonBool(Object, TEXT("placeable"));
		Voxel->MineSeconds = static_cast<float>(JsonNumber(Object, TEXT("mine_seconds")));
		Voxel->bRadioactive = JsonBool(Object, TEXT("radioactive"));
		Voxel->bVolatile = JsonBool(Object, TEXT("volatile"));
		const FString Yield = JsonString(Object, TEXT("yield_item"));
		Voxel->YieldItem = Yield.IsEmpty() ? NAME_None : FName(*Yield);
		return Voxel;
	}

	UAstrosolItemDefinition* ItemFromJson(UObject* Outer, FName PieceKey, const TSharedPtr<FJsonObject>& Object, bool bConsumable)
	{
		UAstrosolItemDefinition* Item = bConsumable
			? static_cast<UAstrosolItemDefinition*>(NewObject<UAstrosolConsumableDefinition>(Outer, NAME_None, RF_Transient))
			: NewObject<UAstrosolItemDefinition>(Outer, NAME_None, RF_Transient);
		if (!Item)
		{
			return nullptr;
		}
		Item->PieceKey = PieceKey;
		Item->Name = JsonString(Object, TEXT("name"));
		Item->Blurb = JsonString(Object, TEXT("blurb"));
		Item->Picture = JsonString(Object, TEXT("unreal_icon"), JsonString(Object, TEXT("picture")));
		Item->Model = JsonString(Object, TEXT("model"));
		Item->bPlaceable = JsonBool(Object, TEXT("placeable"));
		if (UAstrosolConsumableDefinition* Consumable = Cast<UAstrosolConsumableDefinition>(Item))
		{
			Consumable->UseKind = FName(*JsonString(Object, TEXT("use")));
			Consumable->RestoreAmount = static_cast<float>(JsonNumber(Object, TEXT("use_amount")));
		}
		return Item;
	}

	UAstrosolEquipmentDefinition* EquipmentFromJson(UObject* Outer, FName PieceKey, const TSharedPtr<FJsonObject>& Object)
	{
		UAstrosolEquipmentDefinition* Piece = NewObject<UAstrosolEquipmentDefinition>(Outer, NAME_None, RF_Transient);
		if (!Piece)
		{
			return nullptr;
		}
		Piece->PieceKey = PieceKey;
		Piece->Name = JsonString(Object, TEXT("name"));
		Piece->Blurb = JsonString(Object, TEXT("blurb"));
		Piece->Picture = JsonString(Object, TEXT("unreal_icon"), JsonString(Object, TEXT("picture")));
		Piece->Slot = FName(*JsonString(Object, TEXT("slot")));
		Piece->ConverterMultiplier = static_cast<float>(JsonNumber(Object, TEXT("converter_multiplier"), 1.0));
		Piece->SuitInsulation = static_cast<float>(JsonNumber(Object, TEXT("suit_thermal_insulation")));
		Piece->SuitRadiationResistance = static_cast<float>(JsonNumber(Object, TEXT("suit_radiation_resistance")));
		Piece->JetBurnSeconds = static_cast<float>(JsonNumber(Object, TEXT("jet_burn_seconds")));
		Piece->JetThrust = static_cast<float>(JsonNumber(Object, TEXT("jet_thrust")));
		Piece->JetMaxClimbSpeed = static_cast<float>(JsonNumber(Object, TEXT("jet_max_climb_speed")));
		Piece->HydrogenTankSeconds = static_cast<float>(JsonNumber(Object, TEXT("hydrogen_tank_seconds")));
		return Piece;
	}

	UAstrosolRecipeDefinition* RecipeFromJson(UObject* Outer, FName PieceKey, const TSharedPtr<FJsonObject>& Object)
	{
		UAstrosolRecipeDefinition* Recipe = NewObject<UAstrosolRecipeDefinition>(Outer, NAME_None, RF_Transient);
		if (!Recipe)
		{
			return nullptr;
		}
		Recipe->PieceKey = PieceKey;
		Recipe->Title = JsonString(Object, TEXT("title"));
		Recipe->Blurb = JsonString(Object, TEXT("blurb"));
		Recipe->Picture = JsonString(Object, TEXT("unreal_icon"), JsonString(Object, TEXT("picture")));
		Recipe->Station = FName(*JsonString(Object, TEXT("station"), TEXT("suit")));
		Recipe->Tier = static_cast<EAstrosolCraftTier>(static_cast<uint8>(JsonNumber(Object, TEXT("tier"), 0.0)));
		Recipe->Seconds = static_cast<float>(JsonNumber(Object, TEXT("seconds")));
		ReadAmounts(Object, TEXT("inputs"), Recipe->Inputs);
		ReadAmounts(Object, TEXT("outputs"), Recipe->Outputs);
		return Recipe;
	}

	FString RelativePng(const FString& Picture)
	{
		FString Path = Picture;
		Path.ReplaceInline(TEXT("res://"), TEXT(""));
		return Path;
	}

	template <typename TAsset>
	TAsset* LoadAssetIfPresent(const FString& ObjectPath)
	{
		const FString PackageName = FPackageName::ObjectPathToPackageName(ObjectPath);
		if (PackageName.IsEmpty() || !FPackageName::DoesPackageExist(PackageName))
		{
			return nullptr;
		}
		return LoadObject<TAsset>(nullptr, *ObjectPath);
	}
}

UAstrosolContentRegistry* UAstrosolContentRegistry::Get()
{
	using namespace AstrosolContentRegistryPrivate;
	if (!GRegistry)
	{
		GRegistry = NewObject<UAstrosolContentRegistry>(GetTransientPackage(), TEXT("AstrosolContentRegistry"));
		if (!GRegistry)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent registry"),
				TEXT("UAstrosolContentRegistry::Get"),
				TEXT("Could not create the content registry"));
			return nullptr;
		}
		GRegistry->AddToRoot();
	}
	if (!GRegistry->bLoaded)
	{
		GRegistry->LoadAll();
	}
	return GRegistry;
}

void UAstrosolContentRegistry::LoadAtStartup()
{
	Get();
}

void UAstrosolContentRegistry::RegisterVoxel(UAstrosolVoxelDefinition* Voxel)
{
	if (!Voxel || Voxel->PieceKey.IsNone())
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent voxel"),
			TEXT("UAstrosolContentRegistry::RegisterVoxel"),
			TEXT("A voxel piece was missing its key"));
		return;
	}
	Voxels.Add(Voxel->PieceKey, Voxel);
}

void UAstrosolContentRegistry::RegisterItem(UAstrosolItemDefinition* Item)
{
	if (!Item || Item->PieceKey.IsNone())
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent item"),
			TEXT("UAstrosolContentRegistry::RegisterItem"),
			TEXT("An item piece was missing its key"));
		return;
	}
	Items.Add(Item->PieceKey, Item);
}

void UAstrosolContentRegistry::RegisterEquipment(UAstrosolEquipmentDefinition* Piece)
{
	if (!Piece || Piece->PieceKey.IsNone())
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent equipment"),
			TEXT("UAstrosolContentRegistry::RegisterEquipment"),
			TEXT("An equipment piece was missing its key"));
		return;
	}
	Equipment.Add(Piece->PieceKey, Piece);
}

void UAstrosolContentRegistry::RegisterRecipe(UAstrosolRecipeDefinition* Recipe)
{
	if (!Recipe || Recipe->PieceKey.IsNone())
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent recipe"),
			TEXT("UAstrosolContentRegistry::RegisterRecipe"),
			TEXT("A recipe piece was missing its key"));
		return;
	}
	Recipes.Add(Recipe->PieceKey, Recipe);
	RecipeOrder.AddUnique(Recipe->PieceKey);
}

void UAstrosolContentRegistry::LoadAll()
{
	using namespace AstrosolContentRegistryPrivate;

	Voxels.Reset();
	Items.Reset();
	Equipment.Reset();
	Recipes.Reset();
	RecipeOrder.Reset();

	TArray<FName> Keys;
	AstrosolContentSeed::ExpectedVoxelKeys(Keys);
	for (const FName PieceKey : Keys)
	{
		UAstrosolVoxelDefinition* Voxel = AstrosolContentRegistryPrivate::LoadAssetIfPresent<UAstrosolVoxelDefinition>(AstrosolContentSeed::AssetPathFor(TEXT("Voxels"), PieceKey));
		if (!Voxel)
		{
			TSharedPtr<FJsonObject> Json;
			const FString JsonPath = AstrosolContentSeed::JsonPathFor(TEXT("Voxels"), PieceKey);
			if (ReadJsonObject(JsonPath, Json))
			{
				Voxel = VoxelFromJson(this, PieceKey, Json);
			}
		}
		if (!Voxel)
		{
			Voxel = AstrosolContentSeed::MakeVoxel(this, PieceKey);
		}
		if (!Voxel)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent voxel missing"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("Could not load voxel %s"), *PieceKey.ToString()));
			continue;
		}
		if (Voxel->PieceKey.IsNone())
		{
			Voxel->PieceKey = PieceKey;
		}
		RegisterVoxel(Voxel);
	}

	AstrosolContentSeed::ExpectedItemKeys(Keys);
	for (const FName PieceKey : Keys)
	{
		UAstrosolItemDefinition* Item = AstrosolContentRegistryPrivate::LoadAssetIfPresent<UAstrosolItemDefinition>(AstrosolContentSeed::AssetPathFor(TEXT("Items"), PieceKey));
		if (!Item)
		{
			TSharedPtr<FJsonObject> Json;
			if (ReadJsonObject(AstrosolContentSeed::JsonPathFor(TEXT("Items"), PieceKey), Json))
			{
				Item = ItemFromJson(this, PieceKey, Json, false);
			}
		}
		if (!Item)
		{
			Item = AstrosolContentSeed::MakeItem(this, PieceKey);
		}
		if (!Item)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent item missing"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("Could not load item %s"), *PieceKey.ToString()));
			continue;
		}
		if (Item->PieceKey.IsNone())
		{
			Item->PieceKey = PieceKey;
		}
		RegisterItem(Item);
	}

	AstrosolContentSeed::ExpectedConsumableKeys(Keys);
	for (const FName PieceKey : Keys)
	{
		UAstrosolItemDefinition* Item = AstrosolContentRegistryPrivate::LoadAssetIfPresent<UAstrosolConsumableDefinition>(AstrosolContentSeed::AssetPathFor(TEXT("Consumables"), PieceKey));
		if (!Item)
		{
			TSharedPtr<FJsonObject> Json;
			if (ReadJsonObject(AstrosolContentSeed::JsonPathFor(TEXT("Consumables"), PieceKey), Json))
			{
				Item = ItemFromJson(this, PieceKey, Json, true);
			}
		}
		if (!Item)
		{
			Item = AstrosolContentSeed::MakeConsumable(this, PieceKey);
		}
		if (!Item)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent consumable missing"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("Could not load consumable %s"), *PieceKey.ToString()));
			continue;
		}
		if (Item->PieceKey.IsNone())
		{
			Item->PieceKey = PieceKey;
		}
		RegisterItem(Item);
	}

	AstrosolContentSeed::ExpectedEquipmentKeys(Keys);
	for (const FName PieceKey : Keys)
	{
		UAstrosolEquipmentDefinition* Piece = AstrosolContentRegistryPrivate::LoadAssetIfPresent<UAstrosolEquipmentDefinition>(AstrosolContentSeed::AssetPathFor(TEXT("Equipment"), PieceKey));
		if (!Piece)
		{
			TSharedPtr<FJsonObject> Json;
			if (ReadJsonObject(AstrosolContentSeed::JsonPathFor(TEXT("Equipment"), PieceKey), Json))
			{
				Piece = EquipmentFromJson(this, PieceKey, Json);
			}
		}
		if (!Piece)
		{
			Piece = AstrosolContentSeed::MakeEquipment(this, PieceKey);
		}
		if (!Piece)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent equipment missing"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("Could not load equipment %s"), *PieceKey.ToString()));
			continue;
		}
		if (Piece->PieceKey.IsNone())
		{
			Piece->PieceKey = PieceKey;
		}
		RegisterEquipment(Piece);
	}

	AstrosolContentSeed::ExpectedRecipeKeys(Keys);
	for (const FName PieceKey : Keys)
	{
		UAstrosolRecipeDefinition* Recipe = AstrosolContentRegistryPrivate::LoadAssetIfPresent<UAstrosolRecipeDefinition>(AstrosolContentSeed::AssetPathFor(TEXT("Recipes"), PieceKey));
		if (!Recipe)
		{
			TSharedPtr<FJsonObject> Json;
			if (ReadJsonObject(AstrosolContentSeed::JsonPathFor(TEXT("Recipes"), PieceKey), Json))
			{
				Recipe = RecipeFromJson(this, PieceKey, Json);
			}
		}
		if (!Recipe)
		{
			Recipe = AstrosolContentSeed::MakeRecipe(this, PieceKey);
		}
		if (!Recipe)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent recipe missing"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("Could not load recipe %s"), *PieceKey.ToString()));
			continue;
		}
		if (Recipe->PieceKey.IsNone())
		{
			Recipe->PieceKey = PieceKey;
		}
		RegisterRecipe(Recipe);
	}

	CacheUiStrings();
	bLoaded = true;
}

void UAstrosolContentRegistry::CacheUiStrings()
{
	const int32 Count = static_cast<int32>(EAstrosolItemId::Rock) + 1;
	DisplayNames.SetNum(Count);
	Blurbs.SetNum(Count);
	Pictures.SetNum(Count);
	VoxelPngs.SetNum(Count);
	IconPaths.SetNum(Count);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const EAstrosolItemId Id = static_cast<EAstrosolItemId>(Index);
		const FName PieceKey = KeyForItemId(Id);
		FString Name;
		FString BlurbText;
		FString PicturePath;

		if (const UAstrosolEquipmentDefinition* Piece = FindEquipment(PieceKey))
		{
			Name = Piece->Name;
			BlurbText = Piece->Blurb;
			PicturePath = Piece->Picture;
		}
		else if (const UAstrosolItemDefinition* Item = FindItem(PieceKey))
		{
			Name = Item->Name;
			BlurbText = Item->Blurb;
			PicturePath = Item->Picture;
		}
		else if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(PieceKey))
		{
			Name = Voxel->Name;
			BlurbText = Voxel->Blurb;
			PicturePath = Voxel->Picture;
		}

		DisplayNames[Index] = Name;
		Blurbs[Index] = BlurbText;
		Pictures[Index] = PicturePath;
		if (PicturePath.EndsWith(TEXT(".png")))
		{
			VoxelPngs[Index] = AstrosolContentRegistryPrivate::RelativePng(PicturePath);
			IconPaths[Index] = FString();
		}
		else
		{
			VoxelPngs[Index] = FString();
			IconPaths[Index] = PicturePath;
		}
	}
}

const UAstrosolVoxelDefinition* UAstrosolContentRegistry::FindVoxel(FName PieceKey) const
{
	const TObjectPtr<UAstrosolVoxelDefinition>* Found = Voxels.Find(PieceKey);
	return Found ? Found->Get() : nullptr;
}

const UAstrosolItemDefinition* UAstrosolContentRegistry::FindItem(FName PieceKey) const
{
	const TObjectPtr<UAstrosolItemDefinition>* Found = Items.Find(PieceKey);
	return Found ? Found->Get() : nullptr;
}

const UAstrosolConsumableDefinition* UAstrosolContentRegistry::FindConsumable(FName PieceKey) const
{
	return Cast<UAstrosolConsumableDefinition>(FindItem(PieceKey));
}

const UAstrosolEquipmentDefinition* UAstrosolContentRegistry::FindEquipment(FName PieceKey) const
{
	const TObjectPtr<UAstrosolEquipmentDefinition>* Found = Equipment.Find(PieceKey);
	return Found ? Found->Get() : nullptr;
}

const UAstrosolRecipeDefinition* UAstrosolContentRegistry::FindRecipeAsset(FName PieceKey) const
{
	const TObjectPtr<UAstrosolRecipeDefinition>* Found = Recipes.Find(PieceKey);
	return Found ? Found->Get() : nullptr;
}

const UAstrosolRecipeDefinition* UAstrosolContentRegistry::FindRecipeAssetById(EAstrosolRecipeId RecipeId) const
{
	return FindRecipeAsset(KeyForRecipeId(RecipeId));
}

void UAstrosolContentRegistry::GetRecipeAssets(TArray<const UAstrosolRecipeDefinition*>& OutRecipes) const
{
	OutRecipes.Reset();
	for (const FName PieceKey : RecipeOrder)
	{
		if (const UAstrosolRecipeDefinition* Recipe = FindRecipeAsset(PieceKey))
		{
			OutRecipes.Add(Recipe);
		}
	}
}

FName UAstrosolContentRegistry::KeyForItemId(EAstrosolItemId Id) const
{
	switch (Id)
	{
	case EAstrosolItemId::Suit: return FName(TEXT("astrosol:survival_suit"));
	case EAstrosolItemId::Converter: return FName(TEXT("astrosol:survival_matter_converter"));
	case EAstrosolItemId::Oxygen: return FName(TEXT("astrosol:oxygen"));
	case EAstrosolItemId::Water: return FName(TEXT("astrosol:water"));
	case EAstrosolItemId::Recharger: return FName(TEXT("astrosol:basic_suit_recharger"));
	case EAstrosolItemId::Ration: return FName(TEXT("astrosol:emergency_ration"));
	case EAstrosolItemId::Ice: return FName(TEXT("astrosol:ice"));
	case EAstrosolItemId::MedKit: return FName(TEXT("astrosol:med_kit"));
	case EAstrosolItemId::RepairKit: return FName(TEXT("astrosol:suit_repair_kit"));
	case EAstrosolItemId::Hydrogen: return FName(TEXT("astrosol:hydrogen"));
	case EAstrosolItemId::Regolith: return FName(TEXT("astrosol:regolith"));
	case EAstrosolItemId::Basalt: return FName(TEXT("astrosol:basalt"));
	case EAstrosolItemId::RegolithSand: return FName(TEXT("astrosol:regolith_sand"));
	case EAstrosolItemId::BasaltSand: return FName(TEXT("astrosol:basalt_sand"));
	case EAstrosolItemId::CopperOre: return FName(TEXT("astrosol:copper_ore"));
	case EAstrosolItemId::IronOre: return FName(TEXT("astrosol:iron_ore"));
	case EAstrosolItemId::Bauxite: return FName(TEXT("astrosol:bauxite"));
	case EAstrosolItemId::CopperIngot: return FName(TEXT("astrosol:copper_ingot"));
	case EAstrosolItemId::IronIngot: return FName(TEXT("astrosol:iron_ingot"));
	case EAstrosolItemId::AluminumIngot: return FName(TEXT("astrosol:aluminum_ingot"));
	case EAstrosolItemId::Electrolyte: return FName(TEXT("astrosol:electrolyte"));
	case EAstrosolItemId::Gabbro: return FName(TEXT("astrosol:gabbro"));
	case EAstrosolItemId::Peridotite: return FName(TEXT("astrosol:peridotite"));
	case EAstrosolItemId::Bedrock: return FName(TEXT("astrosol:bedrock"));
	case EAstrosolItemId::Ilmenite: return FName(TEXT("astrosol:ilmenite"));
	case EAstrosolItemId::Breccia: return FName(TEXT("astrosol:breccia"));
	case EAstrosolItemId::DarkBasalt: return FName(TEXT("astrosol:dark_basalt"));
	case EAstrosolItemId::Norite: return FName(TEXT("astrosol:norite"));
	case EAstrosolItemId::Pyroxenite: return FName(TEXT("astrosol:pyroxenite"));
	case EAstrosolItemId::HotPeridotite: return FName(TEXT("astrosol:hot_peridotite"));
	case EAstrosolItemId::Cristobalite: return FName(TEXT("astrosol:cristobalite"));
	case EAstrosolItemId::NativeIron: return FName(TEXT("astrosol:native_iron"));
	case EAstrosolItemId::NativeCopper: return FName(TEXT("astrosol:native_copper"));
	case EAstrosolItemId::Anorthite: return FName(TEXT("astrosol:anorthite"));
	case EAstrosolItemId::Troilite: return FName(TEXT("astrosol:troilite"));
	case EAstrosolItemId::Taenite: return FName(TEXT("astrosol:taenite"));
	case EAstrosolItemId::Chromite: return FName(TEXT("astrosol:chromite"));
	case EAstrosolItemId::Thorite: return FName(TEXT("astrosol:thorite"));
	case EAstrosolItemId::Merrillite: return FName(TEXT("astrosol:merrillite"));
	case EAstrosolItemId::Olivine: return FName(TEXT("astrosol:olivine"));
	case EAstrosolItemId::Diamond: return FName(TEXT("astrosol:diamond"));
	case EAstrosolItemId::Zircon: return FName(TEXT("astrosol:zircon"));
	case EAstrosolItemId::Wolframite: return FName(TEXT("astrosol:wolframite"));
	case EAstrosolItemId::Rock: return FName(TEXT("astrosol:rock"));
	default: return NAME_None;
	}
}

EAstrosolItemId UAstrosolContentRegistry::ItemIdForKey(FName PieceKey) const
{
	const FString KeyString = PieceKey.ToString();
	if (KeyString == TEXT("astrosol:survival_suit")) return EAstrosolItemId::Suit;
	if (KeyString == TEXT("astrosol:survival_matter_converter")) return EAstrosolItemId::Converter;
	if (KeyString == TEXT("astrosol:oxygen")) return EAstrosolItemId::Oxygen;
	if (KeyString == TEXT("astrosol:water")) return EAstrosolItemId::Water;
	if (KeyString == TEXT("astrosol:basic_suit_recharger")) return EAstrosolItemId::Recharger;
	if (KeyString == TEXT("astrosol:emergency_ration")) return EAstrosolItemId::Ration;
	if (KeyString == TEXT("astrosol:ice")) return EAstrosolItemId::Ice;
	if (KeyString == TEXT("astrosol:med_kit")) return EAstrosolItemId::MedKit;
	if (KeyString == TEXT("astrosol:suit_repair_kit")) return EAstrosolItemId::RepairKit;
	if (KeyString == TEXT("astrosol:hydrogen")) return EAstrosolItemId::Hydrogen;
	if (KeyString == TEXT("astrosol:regolith")) return EAstrosolItemId::Regolith;
	if (KeyString == TEXT("astrosol:basalt")) return EAstrosolItemId::Basalt;
	if (KeyString == TEXT("astrosol:regolith_sand")) return EAstrosolItemId::RegolithSand;
	if (KeyString == TEXT("astrosol:basalt_sand")) return EAstrosolItemId::BasaltSand;
	if (KeyString == TEXT("astrosol:copper_ore")) return EAstrosolItemId::CopperOre;
	if (KeyString == TEXT("astrosol:iron_ore")) return EAstrosolItemId::IronOre;
	if (KeyString == TEXT("astrosol:bauxite")) return EAstrosolItemId::Bauxite;
	if (KeyString == TEXT("astrosol:copper_ingot")) return EAstrosolItemId::CopperIngot;
	if (KeyString == TEXT("astrosol:iron_ingot")) return EAstrosolItemId::IronIngot;
	if (KeyString == TEXT("astrosol:aluminum_ingot")) return EAstrosolItemId::AluminumIngot;
	if (KeyString == TEXT("astrosol:electrolyte")) return EAstrosolItemId::Electrolyte;
	if (KeyString == TEXT("astrosol:gabbro")) return EAstrosolItemId::Gabbro;
	if (KeyString == TEXT("astrosol:peridotite")) return EAstrosolItemId::Peridotite;
	if (KeyString == TEXT("astrosol:bedrock")) return EAstrosolItemId::Bedrock;
	if (KeyString == TEXT("astrosol:ilmenite")) return EAstrosolItemId::Ilmenite;
	if (KeyString == TEXT("astrosol:breccia")) return EAstrosolItemId::Breccia;
	if (KeyString == TEXT("astrosol:dark_basalt")) return EAstrosolItemId::DarkBasalt;
	if (KeyString == TEXT("astrosol:norite")) return EAstrosolItemId::Norite;
	if (KeyString == TEXT("astrosol:pyroxenite")) return EAstrosolItemId::Pyroxenite;
	if (KeyString == TEXT("astrosol:hot_peridotite")) return EAstrosolItemId::HotPeridotite;
	if (KeyString == TEXT("astrosol:cristobalite")) return EAstrosolItemId::Cristobalite;
	if (KeyString == TEXT("astrosol:native_iron")) return EAstrosolItemId::NativeIron;
	if (KeyString == TEXT("astrosol:native_copper")) return EAstrosolItemId::NativeCopper;
	if (KeyString == TEXT("astrosol:anorthite")) return EAstrosolItemId::Anorthite;
	if (KeyString == TEXT("astrosol:troilite")) return EAstrosolItemId::Troilite;
	if (KeyString == TEXT("astrosol:taenite")) return EAstrosolItemId::Taenite;
	if (KeyString == TEXT("astrosol:chromite")) return EAstrosolItemId::Chromite;
	if (KeyString == TEXT("astrosol:thorite")) return EAstrosolItemId::Thorite;
	if (KeyString == TEXT("astrosol:merrillite")) return EAstrosolItemId::Merrillite;
	if (KeyString == TEXT("astrosol:olivine")) return EAstrosolItemId::Olivine;
	if (KeyString == TEXT("astrosol:diamond")) return EAstrosolItemId::Diamond;
	if (KeyString == TEXT("astrosol:zircon")) return EAstrosolItemId::Zircon;
	if (KeyString == TEXT("astrosol:wolframite")) return EAstrosolItemId::Wolframite;
	if (KeyString == TEXT("astrosol:rock")) return EAstrosolItemId::Rock;
	return EAstrosolItemId::None;
}

FName UAstrosolContentRegistry::KeyForRecipeId(EAstrosolRecipeId RecipeId) const
{
	switch (RecipeId)
	{
	case EAstrosolRecipeId::Water: return FName(TEXT("astrosol:water"));
	case EAstrosolRecipeId::OxygenHydrogen: return FName(TEXT("astrosol:oxygen_and_hydrogen"));
	case EAstrosolRecipeId::RegolithSand: return FName(TEXT("astrosol:regolith_sand"));
	case EAstrosolRecipeId::BasaltSand: return FName(TEXT("astrosol:basalt_sand"));
	case EAstrosolRecipeId::CopperIngots: return FName(TEXT("astrosol:copper_ingots"));
	case EAstrosolRecipeId::IronIngots: return FName(TEXT("astrosol:iron_ingots"));
	case EAstrosolRecipeId::AluminumIngots: return FName(TEXT("astrosol:aluminum_ingots"));
	case EAstrosolRecipeId::Electrolyte: return FName(TEXT("astrosol:electrolyte_from_regolith_sand"));
	case EAstrosolRecipeId::ElectrolyteFromBasaltSand: return FName(TEXT("astrosol:electrolyte_from_basalt_sand"));
	case EAstrosolRecipeId::BasicSuitRecharger: return FName(TEXT("astrosol:basic_suit_recharger"));
	default: return NAME_None;
	}
}

EAstrosolRecipeId UAstrosolContentRegistry::RecipeIdForKey(FName PieceKey) const
{
	const FString KeyString = PieceKey.ToString();
	if (KeyString == TEXT("astrosol:water")) return EAstrosolRecipeId::Water;
	if (KeyString == TEXT("astrosol:oxygen_and_hydrogen")) return EAstrosolRecipeId::OxygenHydrogen;
	if (KeyString == TEXT("astrosol:regolith_sand")) return EAstrosolRecipeId::RegolithSand;
	if (KeyString == TEXT("astrosol:basalt_sand")) return EAstrosolRecipeId::BasaltSand;
	if (KeyString == TEXT("astrosol:copper_ingots")) return EAstrosolRecipeId::CopperIngots;
	if (KeyString == TEXT("astrosol:iron_ingots")) return EAstrosolRecipeId::IronIngots;
	if (KeyString == TEXT("astrosol:aluminum_ingots")) return EAstrosolRecipeId::AluminumIngots;
	if (KeyString == TEXT("astrosol:electrolyte_from_regolith_sand")) return EAstrosolRecipeId::Electrolyte;
	if (KeyString == TEXT("astrosol:electrolyte_from_basalt_sand")) return EAstrosolRecipeId::ElectrolyteFromBasaltSand;
	if (KeyString == TEXT("astrosol:basic_suit_recharger")) return EAstrosolRecipeId::BasicSuitRecharger;
	return EAstrosolRecipeId::None;
}

const TCHAR* UAstrosolContentRegistry::DisplayName(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return DisplayNames.IsValidIndex(Index) ? *DisplayNames[Index] : TEXT("");
}

const TCHAR* UAstrosolContentRegistry::Blurb(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return Blurbs.IsValidIndex(Index) ? *Blurbs[Index] : TEXT("");
}

const TCHAR* UAstrosolContentRegistry::Picture(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return Pictures.IsValidIndex(Index) ? *Pictures[Index] : TEXT("");
}

const TCHAR* UAstrosolContentRegistry::VoxelAlbedoPng(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return VoxelPngs.IsValidIndex(Index) ? *VoxelPngs[Index] : TEXT("");
}

const TCHAR* UAstrosolContentRegistry::IconPath(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return IconPaths.IsValidIndex(Index) ? *IconPaths[Index] : TEXT("");
}

bool UAstrosolContentRegistry::IsConsumable(EAstrosolItemId Id) const
{
	return FindConsumable(KeyForItemId(Id)) != nullptr;
}

bool UAstrosolContentRegistry::IsPlaceable(EAstrosolItemId Id) const
{
	const FName PieceKey = KeyForItemId(Id);
	if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(PieceKey))
	{
		return Voxel->bPlaceable;
	}
	if (const UAstrosolItemDefinition* Item = FindItem(PieceKey))
	{
		return Item->bPlaceable;
	}
	return false;
}

bool UAstrosolContentRegistry::CanEquipInConverterSlot(EAstrosolItemId Id) const
{
	const UAstrosolEquipmentDefinition* Piece = FindEquipment(KeyForItemId(Id));
	return Piece && Piece->Slot == FName(TEXT("tool"));
}

float UAstrosolContentRegistry::MineSeconds(EAstrosolItemId Id) const
{
	if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(KeyForItemId(Id)))
	{
		return Voxel->MineSeconds;
	}
	return 0.0f;
}

float UAstrosolContentRegistry::ConsumableRestore(EAstrosolItemId Id) const
{
	if (const UAstrosolConsumableDefinition* Consumable = FindConsumable(KeyForItemId(Id)))
	{
		return Consumable->RestoreAmount;
	}
	return 0.0f;
}

FName UAstrosolContentRegistry::ConsumableUseKind(EAstrosolItemId Id) const
{
	if (const UAstrosolConsumableDefinition* Consumable = FindConsumable(KeyForItemId(Id)))
	{
		return Consumable->UseKind;
	}
	return NAME_None;
}

float UAstrosolContentRegistry::ConverterMultiplier() const
{
	if (const UAstrosolEquipmentDefinition* Piece = FindEquipment(FName(TEXT("astrosol:survival_matter_converter"))))
	{
		return Piece->ConverterMultiplier;
	}
	AstrosolLogFailure(
		TEXT("AstrosolContent converter"),
		TEXT("UAstrosolContentRegistry::ConverterMultiplier"),
		TEXT("Survival matter converter piece was missing, so multiplier 1 was used"));
	return 1.0f;
}

FName UAstrosolContentRegistry::YieldItemKey(EAstrosolItemId VoxelId) const
{
	if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(KeyForItemId(VoxelId)))
	{
		return Voxel->YieldItem;
	}
	return NAME_None;
}
