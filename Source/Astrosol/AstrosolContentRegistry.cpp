#include "AstrosolContentRegistry.h"
#include "AstrosolUi.h"

#include "Astrosol.h"
#include "AstrosolConsumableDefinition.h"
#include "AstrosolEquipmentDefinition.h"
#include "AstrosolGameConfig.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolRecipeDefinition.h"
#include "AstrosolVoxelDefinition.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/CriticalSection.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"

#include <atomic>

namespace AstrosolContentRegistryPrivate
{
	UAstrosolContentRegistry* GRegistry = nullptr;
	FCriticalSection GLoadLock;
	FAstrosolTerrainTable GEmptyTerrainTable;
	std::atomic<bool> GTerrainReady{false};

	struct FPendingFile
	{
		FString Path;
		FString FileName;
		FString Id;
	};

	void LogSkip(const FString& FileName, const FString& Why)
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent skip"),
			TEXT("UAstrosolContentRegistry::LoadAll"),
			FString::Printf(TEXT("%s: %s"), *FileName, *Why));
	}

	FString ContentRoot()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("assets/content"));
	}

	void CollectJsonFiles(const FString& Folder, TArray<FPendingFile>& OutFiles)
	{
		OutFiles.Reset();
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Folder, TEXT("*.json"), true, false);
		Found.Sort();
		for (const FString& Path : Found)
		{
			FPendingFile File;
			File.Path = Path;
			File.FileName = FPaths::GetCleanFilename(Path);
			File.Id = FPaths::GetBaseFilename(Path);
			if (File.Id.IsEmpty())
			{
				LogSkip(File.FileName, TEXT("file name is empty"));
				continue;
			}
			OutFiles.Add(File);
		}
	}

	bool ReadJsonObject(const FString& Path, TSharedPtr<FJsonObject>& OutObject, FString* OutText = nullptr)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			return false;
		}
		if (OutText)
		{
			*OutText = Text;
		}

		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, OutObject) && OutObject.IsValid();
	}

	FString JsonKeyString(FStringView Key)
	{
		return FString(Key);
	}

	void ExtractObjectKeys(const FString& Text, const TCHAR* Field, TArray<FString>& OutKeys)
	{
		OutKeys.Reset();
		const FString Needle = FString::Printf(TEXT("\"%s\""), Field);
		int32 Pos = Text.Find(Needle, ESearchCase::CaseSensitive);
		if (Pos == INDEX_NONE)
		{
			return;
		}
		Pos += Needle.Len();
		while (Pos < Text.Len() && Text[Pos] != TCHAR('{') && Text[Pos] != TCHAR('['))
		{
			++Pos;
		}
		if (Pos >= Text.Len() || Text[Pos] != TCHAR('{'))
		{
			return;
		}
		++Pos;
		while (Pos < Text.Len())
		{
			while (Pos < Text.Len() && Text[Pos] != TCHAR('"') && Text[Pos] != TCHAR('}'))
			{
				++Pos;
			}
			if (Pos >= Text.Len() || Text[Pos] == TCHAR('}'))
			{
				return;
			}
			++Pos;
			FString Key;
			while (Pos < Text.Len() && Text[Pos] != TCHAR('"'))
			{
				Key.AppendChar(Text[Pos]);
				++Pos;
			}
			if (Pos < Text.Len())
			{
				++Pos;
			}
			OutKeys.Add(Key);

			int32 Depth = 0;
			bool bInString = false;
			while (Pos < Text.Len())
			{
				const TCHAR Char = Text[Pos++];
				if (bInString)
				{
					if (Char == TCHAR('"') && (Pos < 2 || Text[Pos - 2] != TCHAR('\\')))
					{
						bInString = false;
					}
					continue;
				}
				if (Char == TCHAR('"'))
				{
					bInString = true;
					continue;
				}
				if (Char == TCHAR('{') || Char == TCHAR('['))
				{
					++Depth;
					continue;
				}
				if (Char == TCHAR('}') || Char == TCHAR(']'))
				{
					if (Depth == 0)
					{
						return;
					}
					--Depth;
					continue;
				}
				if (Char == TCHAR(',') && Depth == 0)
				{
					break;
				}
			}
		}
	}

	void ReorderAmounts(TArray<FAstrosolRecipeAmount>& Amounts, const TArray<FString>& Keys)
	{
		if (Keys.Num() == 0 || Amounts.Num() == 0)
		{
			return;
		}
		TArray<FAstrosolRecipeAmount> Ordered;
		Ordered.Reserve(Amounts.Num());
		TSet<FName> Used;
		for (const FString& RawKey : Keys)
		{
			FString Key = RawKey;
			if (!Key.Contains(TEXT(":")))
			{
				Key = FString(TEXT("astrosol:")) + Key;
			}
			const FName PieceKey(*Key);
			for (const FAstrosolRecipeAmount& Amount : Amounts)
			{
				if (Amount.PieceKey == PieceKey && !Used.Contains(PieceKey))
				{
					Ordered.Add(Amount);
					Used.Add(PieceKey);
					break;
				}
			}
		}
		for (const FAstrosolRecipeAmount& Amount : Amounts)
		{
			if (!Used.Contains(Amount.PieceKey))
			{
				Ordered.Add(Amount);
			}
		}
		if (Ordered.Num() == Amounts.Num())
		{
			Amounts = MoveTemp(Ordered);
		}
	}

	FString JsonString(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, const FString& Fallback = FString())
	{
		FString Value;
		return Object.IsValid() && Object->TryGetStringField(Field, Value) ? Value : Fallback;
	}

	bool JsonHas(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		return Object.IsValid() && Object->HasField(Field);
	}

	bool JsonBool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool Fallback)
	{
		bool Value = Fallback;
		if (Object.IsValid() && Object->HasField(Field))
		{
			Object->TryGetBoolField(Field, Value);
		}
		return Value;
	}

	bool JsonNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double& OutValue)
	{
		return Object.IsValid() && Object->TryGetNumberField(Field, OutValue);
	}

	double JsonNumberOr(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Fallback)
	{
		double Value = Fallback;
		JsonNumber(Object, Field, Value);
		return Value;
	}

	void ReadUi(FName Key, const TSharedPtr<FJsonObject>& Object)
	{
		const TSharedPtr<FJsonObject>* Ui = nullptr;
		if (Object->TryGetObjectField(TEXT("ui"), Ui) && Ui)
		{
			AstrosolUi::AddObjectUi(Key, *Ui);
		}
	}

	FName MakePieceKey(const FString& Id, const TSharedPtr<FJsonObject>& Object)
	{
		FString Key = JsonString(Object, TEXT("key"));
		Key.TrimStartAndEndInline();
		if (Key.IsEmpty())
		{
			Key = Id;
		}
		if (!Key.Contains(TEXT(":")))
		{
			Key = FString(TEXT("astrosol:")) + Key;
		}
		return FName(*Key);
	}

	FString ShortId(FName PieceKey)
	{
		FString Short = PieceKey.ToString();
		if (Short.StartsWith(TEXT("astrosol:")))
		{
			Short.RightChopInline(9);
		}
		return Short;
	}

	FString NormalizeIcon(const FString& Icon)
	{
		FString Path = Icon;
		Path.TrimStartAndEndInline();
		Path.ReplaceInline(TEXT("res://"), TEXT(""));
		if (Path.StartsWith(TEXT("/Game/")))
		{
			int32 Slash = INDEX_NONE;
			Path.FindLastChar(TCHAR('/'), Slash);
			const FString Leaf = Slash == INDEX_NONE ? Path : Path.Mid(Slash + 1);
			if (!Leaf.Contains(TEXT(".")))
			{
				Path = Path + TEXT(".") + Leaf;
			}
		}
		return Path;
	}

	bool IsKnownUse(const FString& Use)
	{
		return Use == TEXT("oxygen")
			|| Use == TEXT("thirst")
			|| Use == TEXT("energy")
			|| Use == TEXT("hunger")
			|| Use == TEXT("health")
			|| Use == TEXT("suit_integrity")
			|| Use == TEXT("hydrogen");
	}

	bool IsKnownKind(const FString& Kind)
	{
		return Kind == TEXT("host")
			|| Kind == TEXT("ore")
			|| Kind == TEXT("ice")
			|| Kind == TEXT("bedrock")
			|| Kind == TEXT("air");
	}

	bool IsKnownSlot(const FString& Slot)
	{
		return Slot == TEXT("suit") || Slot == TEXT("tool") || Slot == TEXT("upgrade");
	}

	// Share of ore sites, 0 to 1, that may hold an ore of this rarity. 10 is most common, 1 is rarest.
	float SiteShareForRarity(float Rarity, float CommonShare, float RareShare)
	{
		const float T = FMath::Clamp((10.0f - Rarity) / 9.0f, 0.0f, 1.0f);
		return CommonShare * FMath::Pow(RareShare / CommonShare, T);
	}

	float OreShareFromConfig(const TCHAR* Key, float FallbackPercent)
	{
		float Percent = AstrosolGameConfig::GetFloat(Key, FallbackPercent);
		if (!FMath::IsFinite(Percent) || Percent <= 0.0f || Percent > 100.0f)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent ore rarity"),
				TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
				FString::Printf(TEXT("%s %.3f is outside 0 to 100; using %.3f"), Key, Percent, FallbackPercent));
			Percent = FallbackPercent;
		}
		return Percent / 100.0f;
	}

	int32 SaltFromId(const FString& Id)
	{
		const uint32 Hash = FCrc::StrCrc32(*Id);
		const int32 Salt = static_cast<int32>(Hash & 0x7fffffff);
		return Salt == 0 ? 1 : Salt;
	}

	void ExpandOreCurve(
		float MinDepth,
		float MaxDepth,
		TArray<FAstrosolVoxelCurvePoint>& Points,
		const FString& FileName)
	{
		const float EdgePercent = AstrosolGameConfig::GetFloat(TEXT("ore_curve_edge_percent"), 12.0f);
		const float PeakPercent = AstrosolGameConfig::GetFloat(TEXT("ore_curve_peak_percent"), 36.0f);

		if (Points.Num() == 0)
		{
			FAstrosolVoxelCurvePoint A;
			A.Depth = MinDepth;
			A.Percent = EdgePercent;
			FAstrosolVoxelCurvePoint B;
			B.Depth = (MinDepth + MaxDepth) * 0.5f;
			B.Percent = PeakPercent;
			FAstrosolVoxelCurvePoint C;
			C.Depth = MaxDepth;
			C.Percent = EdgePercent;
			Points.Add(A);
			Points.Add(B);
			Points.Add(C);
			return;
		}

		if (Points.Num() == 2)
		{
			FAstrosolVoxelCurvePoint Mid;
			Mid.Depth = (Points[0].Depth + Points[1].Depth) * 0.5f;
			Mid.Percent = PeakPercent;
			Points.Insert(Mid, 1);
			return;
		}

		if (Points.Num() == 1)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent ore curve"),
				TEXT("UAstrosolContentRegistry::LoadAll"),
				FString::Printf(TEXT("%s: ore curve needs two points or more"), *FileName));
			Points.Reset();
		}
	}

	bool ReadCurve(const TSharedPtr<FJsonObject>& Spawn, TArray<FAstrosolVoxelCurvePoint>& OutPoints, const FString& FileName)
	{
		OutPoints.Reset();
		if (!Spawn.IsValid() || !Spawn->HasField(TEXT("curve")))
		{
			return true;
		}

		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!Spawn->TryGetArrayField(TEXT("curve"), Rows) || !Rows)
		{
			LogSkip(FileName, TEXT("spawn.curve is not a list"));
			return false;
		}

		for (const TSharedPtr<FJsonValue>& RowValue : *Rows)
		{
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (!RowValue.IsValid() || !RowValue->TryGetArray(Pair) || !Pair || Pair->Num() < 2)
			{
				LogSkip(FileName, TEXT("spawn.curve point is not [depth, percent]"));
				return false;
			}
			FAstrosolVoxelCurvePoint Point;
			Point.Depth = static_cast<float>((*Pair)[0]->AsNumber());
			Point.Percent = static_cast<float>((*Pair)[1]->AsNumber());
			OutPoints.Add(Point);
		}
		return true;
	}

	bool ReadHeld(const TSharedPtr<FJsonObject>& Object, UAstrosolItemDefinition* Item, const FString& FileName)
	{
		if (!Object.IsValid() || !Object->HasField(TEXT("held")))
		{
			return true;
		}

		const TSharedPtr<FJsonObject>* Held = nullptr;
		if (!Object->TryGetObjectField(TEXT("held"), Held) || !Held || !Held->IsValid())
		{
			LogSkip(FileName, TEXT("held is not an object"));
			return false;
		}

		Item->HeldMeshes = JsonString(*Held, TEXT("meshes"));
		Item->HeldSizeCm = static_cast<float>(JsonNumberOr(*Held, TEXT("size_cm"), 0.0));
		const TArray<TSharedPtr<FJsonValue>>* Offset = nullptr;
		if ((*Held)->TryGetArrayField(TEXT("offset"), Offset) && Offset && Offset->Num() >= 3)
		{
			Item->HeldOffset = FVector(
				(*Offset)[0]->AsNumber(),
				(*Offset)[1]->AsNumber(),
				(*Offset)[2]->AsNumber());
		}
		if (Item->HeldMeshes.IsEmpty() || Item->HeldSizeCm <= 0.0f)
		{
			LogSkip(FileName, TEXT("held is missing meshes or size_cm"));
			return false;
		}
		Item->bHasHeld = true;
		return true;
	}

	bool ReadMachine(const TSharedPtr<FJsonObject>& Object, UAstrosolItemDefinition* Item, const FString& FileName)
	{
		if (!Object.IsValid() || !Object->HasField(TEXT("machine")))
		{
			return true;
		}
		const TSharedPtr<FJsonObject>* Machine = nullptr;
		if (!Object->TryGetObjectField(TEXT("machine"), Machine) || !Machine || !Machine->IsValid())
		{
			LogSkip(FileName, TEXT("machine is not an object"));
			return false;
		}
		const FString Kind = JsonString(*Machine, TEXT("kind")).TrimStartAndEnd().ToLower();
		if (Kind.IsEmpty())
		{
			LogSkip(FileName, TEXT("machine is missing kind"));
			return false;
		}
		Item->MachineKind = FName(*Kind);
		const FString Station = JsonString(*Machine, TEXT("station")).TrimStartAndEnd().ToLower();
		Item->MachineStation = Station.IsEmpty() ? Item->MachineKind : FName(*Station);
		Item->MachineTier = static_cast<int32>(JsonNumberOr(*Machine, TEXT("tier"), 0.0));
		Item->bSuitPlug = JsonBool(*Machine, TEXT("suit_plug"), false);
		Item->PowerDraw = static_cast<float>(JsonNumberOr(*Machine, TEXT("power_draw"), 0.0));
		Item->PowerMake = static_cast<float>(JsonNumberOr(*Machine, TEXT("power_make"), 0.0));
		Item->BatteryCapacity = static_cast<float>(JsonNumberOr(*Machine, TEXT("battery_capacity"), 0.0));
		Item->FuelSlots = static_cast<int32>(JsonNumberOr(*Machine, TEXT("fuel_slots"), 0.0));
		Item->FuelA = FName(*JsonString(*Machine, TEXT("fuel_a")).TrimStartAndEnd());
		Item->FuelB = FName(*JsonString(*Machine, TEXT("fuel_b")).TrimStartAndEnd());
		Item->FuelSeconds = static_cast<float>(JsonNumberOr(*Machine, TEXT("fuel_seconds"), 0.0));
		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		if ((*Machine)->TryGetArrayField(TEXT("size_cm"), Size) && Size && Size->Num() >= 3)
		{
			Item->MachineSizeCm = FVector((*Size)[0]->AsNumber(), (*Size)[1]->AsNumber(), (*Size)[2]->AsNumber());
		}
		const FString Color = JsonString(*Machine, TEXT("color"));
		if (!Color.IsEmpty())
		{
			Item->MachineColor = FLinearColor::FromSRGBColor(FColor::FromHex(Color));
		}
		Item->MachineMesh = JsonString(*Machine, TEXT("mesh")).TrimStartAndEnd();
		Item->bPlaceable = true;
		return true;
	}

	bool ReadBuild(const TSharedPtr<FJsonObject>& Object, UAstrosolItemDefinition* Item, const FString& FileName)
	{
		if (!Object.IsValid() || !Object->HasField(TEXT("build")))
		{
			return true;
		}
		const TSharedPtr<FJsonObject>* Build = nullptr;
		if (!Object->TryGetObjectField(TEXT("build"), Build) || !Build || !Build->IsValid())
		{
			LogSkip(FileName, TEXT("build is not an object"));
			return false;
		}
		const FString Kind = JsonString(*Build, TEXT("kind")).TrimStartAndEnd().ToLower();
		if (Kind != TEXT("cube") && Kind != TEXT("door") && Kind != TEXT("ladder") && Kind != TEXT("pipe"))
		{
			LogSkip(FileName, TEXT("build.kind must be cube, door, ladder, or pipe"));
			return false;
		}
		Item->BuildKind = FName(*Kind);
		Item->bAirtight = JsonBool(*Build, TEXT("airtight"), true);
		Item->HeatLeak = static_cast<float>(JsonNumberOr(*Build, TEXT("heat_leak"), 1.0));
		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		if ((*Build)->TryGetArrayField(TEXT("size_cm"), Size) && Size && Size->Num() >= 3)
		{
			Item->BuildSizeCm = FVector((*Size)[0]->AsNumber(), (*Size)[1]->AsNumber(), (*Size)[2]->AsNumber());
		}
		const FString Color = JsonString(*Build, TEXT("color"));
		if (!Color.IsEmpty())
		{
			Item->BuildColor = FLinearColor::FromSRGBColor(FColor::FromHex(Color));
		}
		Item->BuildMesh = JsonString(*Build, TEXT("mesh")).TrimStartAndEnd();
		Item->bPlaceable = true;
		return true;
	}

	bool ReadAmountObject(
		const TSharedPtr<FJsonObject>& Object,
		const TCHAR* Field,
		TArray<FAstrosolRecipeAmount>& OutAmounts,
		const FString& FileName)
	{
		OutAmounts.Reset();
		const TSharedPtr<FJsonObject>* Amounts = nullptr;
		if (!Object.IsValid() || !Object->TryGetObjectField(Field, Amounts) || !Amounts || !Amounts->IsValid())
		{
			LogSkip(FileName, FString::Printf(TEXT("%s is missing or is not an object"), Field));
			return false;
		}

		for (const auto& Pair : (*Amounts)->Values)
		{
			const FString EntryKey = JsonKeyString(Pair.Key.ToView());
			if (EntryKey.IsEmpty() || !Pair.Value.IsValid() || Pair.Value->Type != EJson::Number)
			{
				LogSkip(FileName, FString::Printf(TEXT("%s has a bad entry"), Field));
				return false;
			}
			const int32 Count = static_cast<int32>(Pair.Value->AsNumber());
			if (Count < 1)
			{
				LogSkip(FileName, FString::Printf(TEXT("%s count for %s is below 1"), Field, *EntryKey));
				return false;
			}
			FAstrosolRecipeAmount Amount;
			FString Key = EntryKey;
			if (!Key.Contains(TEXT(":")))
			{
				Key = FString(TEXT("astrosol:")) + Key;
			}
			Amount.PieceKey = FName(*Key);
			Amount.Count = Count;
			OutAmounts.Add(Amount);
		}

		if (OutAmounts.Num() == 0)
		{
			LogSkip(FileName, FString::Printf(TEXT("%s is empty"), Field));
			return false;
		}
		return true;
	}

	UAstrosolVoxelDefinition* VoxelFromJson(UObject* Outer, const FPendingFile& File, const TSharedPtr<FJsonObject>& Object)
	{
		const FString Name = JsonString(Object, TEXT("name"));
		const FString Kind = JsonString(Object, TEXT("kind")).ToLower();
		if (Name.IsEmpty())
		{
			LogSkip(File.FileName, TEXT("missing required field name"));
			return nullptr;
		}
		if (!IsKnownKind(Kind))
		{
			LogSkip(File.FileName, FString::Printf(TEXT("unknown kind '%s'"), *Kind));
			return nullptr;
		}

		const bool bNeedsMaterial = Kind != TEXT("air");
		const FString Material = JsonString(Object, TEXT("material"));
		if (bNeedsMaterial && Material.IsEmpty())
		{
			LogSkip(File.FileName, TEXT("missing required field material"));
			return nullptr;
		}

		UAstrosolVoxelDefinition* Voxel = NewObject<UAstrosolVoxelDefinition>(Outer, NAME_None, RF_Transient);
		if (!Voxel)
		{
			LogSkip(File.FileName, TEXT("could not create a voxel definition"));
			return nullptr;
		}

		Voxel->PieceKey = MakePieceKey(File.Id, Object);
		Voxel->Name = Name;
		Voxel->Blurb = JsonString(Object, TEXT("description"));
		Voxel->Picture = NormalizeIcon(JsonString(Object, TEXT("icon")));
		Voxel->Kind = FName(*Kind);
		Voxel->MineSeconds = static_cast<float>(JsonNumberOr(Object, TEXT("mine_seconds"), 0.0));
		const bool bDefaultPlaceable = Kind == TEXT("host") || Kind == TEXT("ore") || Kind == TEXT("ice");
		Voxel->bPlaceable = JsonBool(Object, TEXT("placeable"), bDefaultPlaceable);
		Voxel->bRadioactive = JsonBool(Object, TEXT("radioactive"), false);
		Voxel->bVolatile = JsonBool(Object, TEXT("volatile"), false);
		const bool bDefaultAirtight = Kind != TEXT("air") && File.Id != TEXT("regolith");
		Voxel->bAirtight = JsonBool(Object, TEXT("airtight"), bDefaultAirtight);
		Voxel->HeatLeak = static_cast<float>(JsonNumberOr(Object, TEXT("heat_leak"), Kind == TEXT("air") ? 0.0 : 1.0));
		Voxel->Material = Material;

		if (JsonHas(Object, TEXT("material_slot")))
		{
			const int32 Slot = static_cast<int32>(JsonNumberOr(Object, TEXT("material_slot"), -1.0));
			if (Slot < 0 || Slot > 255)
			{
				LogSkip(File.FileName, TEXT("material_slot is outside 0..255"));
				return nullptr;
			}
			Voxel->MaterialSlot = Slot;
		}

		FString Yield;
		if (JsonHas(Object, TEXT("yields")))
		{
			Yield = JsonString(Object, TEXT("yields"));
		}
		else if (Kind == TEXT("air") || Kind == TEXT("bedrock"))
		{
			Yield.Reset();
		}
		else
		{
			Yield = ShortId(Voxel->PieceKey);
		}
		if (Yield.IsEmpty())
		{
			Voxel->YieldItem = NAME_None;
		}
		else
		{
			if (!Yield.Contains(TEXT(":")))
			{
				Yield = FString(TEXT("astrosol:")) + Yield;
			}
			Voxel->YieldItem = FName(*Yield);
		}

		if (Kind == TEXT("ore") && Object->HasField(TEXT("spawn")))
		{
			const TSharedPtr<FJsonObject>* Spawn = nullptr;
			if (!Object->TryGetObjectField(TEXT("spawn"), Spawn) || !Spawn || !Spawn->IsValid())
			{
				LogSkip(File.FileName, TEXT("spawn is not an object"));
				return nullptr;
			}
			double MinDepth = 0.0;
			double MaxDepth = 0.0;
			if (!JsonNumber(*Spawn, TEXT("min_depth"), MinDepth) || !JsonNumber(*Spawn, TEXT("max_depth"), MaxDepth))
			{
				LogSkip(File.FileName, TEXT("spawn is missing min_depth or max_depth"));
				return nullptr;
			}
			Voxel->bHasSpawn = true;
			Voxel->SpawnMinDepth = static_cast<float>(MinDepth);
			Voxel->SpawnMaxDepth = static_cast<float>(MaxDepth);
			const TSharedPtr<FJsonValue> RarityValue = (*Spawn)->TryGetField(TEXT("rarity"));
			const double Rarity = RarityValue.IsValid() && RarityValue->Type == EJson::Number ? RarityValue->AsNumber() : 0.0;
			if (!FMath::IsFinite(Rarity) || Rarity < 1.0 || Rarity > 10.0)
			{
				LogSkip(File.FileName, TEXT("spawn.rarity must be a number from 1 (rarest) to 10 (most common)"));
				return nullptr;
			}
			Voxel->SpawnRarity = static_cast<float>(Rarity);
			if (JsonHas(*Spawn, TEXT("site_span")))
			{
				AstrosolLogFailure(
					TEXT("AstrosolContent ore rarity"),
					TEXT("UAstrosolContentRegistry::LoadAll"),
					FString::Printf(TEXT("%s: spawn.site_span is no longer used; rarity alone sets how often an ore spawns"), *File.FileName));
			}
			if (JsonHas(*Spawn, TEXT("salt")))
			{
				Voxel->SpawnSalt = static_cast<int32>(JsonNumberOr(*Spawn, TEXT("salt"), 0.0));
			}
			Voxel->SpawnOrder = static_cast<int32>(JsonNumberOr(*Spawn, TEXT("order"), 1000.0));
			if (!ReadCurve(*Spawn, Voxel->SpawnCurve, File.FileName))
			{
				return nullptr;
			}
			ExpandOreCurve(Voxel->SpawnMinDepth, Voxel->SpawnMaxDepth, Voxel->SpawnCurve, File.FileName);
			if (Voxel->SpawnCurve.Num() < 2)
			{
				LogSkip(File.FileName, TEXT("ore curve could not be expanded"));
				return nullptr;
			}
		}

		return Voxel;
	}

	UAstrosolItemDefinition* ItemFromJson(
		UObject* Outer,
		const FPendingFile& File,
		const TSharedPtr<FJsonObject>& Object,
		bool bConsumable)
	{
		const FString Name = JsonString(Object, TEXT("name"));
		if (Name.IsEmpty())
		{
			LogSkip(File.FileName, TEXT("missing required field name"));
			return nullptr;
		}

		UAstrosolItemDefinition* Item = bConsumable
			? static_cast<UAstrosolItemDefinition*>(NewObject<UAstrosolConsumableDefinition>(Outer, NAME_None, RF_Transient))
			: NewObject<UAstrosolItemDefinition>(Outer, NAME_None, RF_Transient);
		if (!Item)
		{
			LogSkip(File.FileName, TEXT("could not create an item definition"));
			return nullptr;
		}

		Item->PieceKey = MakePieceKey(File.Id, Object);
		Item->Name = Name;
		Item->Blurb = JsonString(Object, TEXT("description"));
		Item->Picture = NormalizeIcon(JsonString(Object, TEXT("icon")));
		Item->bPlaceable = JsonBool(Object, TEXT("placeable"), false);
		if (!ReadHeld(Object, Item, File.FileName))
		{
			return nullptr;
		}
		if (!ReadMachine(Object, Item, File.FileName))
		{
			return nullptr;
		}
		if (!ReadBuild(Object, Item, File.FileName))
		{
			return nullptr;
		}

		if (UAstrosolConsumableDefinition* Consumable = Cast<UAstrosolConsumableDefinition>(Item))
		{
			const FString Use = JsonString(Object, TEXT("use")).ToLower();
			if (!IsKnownUse(Use))
			{
				LogSkip(File.FileName, FString::Printf(TEXT("unknown use '%s'"), *Use));
				return nullptr;
			}
			double Amount = 0.0;
			if (!JsonNumber(Object, TEXT("use_amount"), Amount))
			{
				LogSkip(File.FileName, TEXT("missing required field use_amount"));
				return nullptr;
			}
			Consumable->UseKind = FName(*Use);
			Consumable->RestoreAmount = static_cast<float>(Amount);
		}
		return Item;
	}

	UAstrosolEquipmentDefinition* EquipmentFromJson(UObject* Outer, const FPendingFile& File, const TSharedPtr<FJsonObject>& Object)
	{
		const FString Name = JsonString(Object, TEXT("name"));
		const FString Slot = JsonString(Object, TEXT("slot")).ToLower();
		if (Name.IsEmpty())
		{
			LogSkip(File.FileName, TEXT("missing required field name"));
			return nullptr;
		}
		if (!IsKnownSlot(Slot))
		{
			LogSkip(File.FileName, FString::Printf(TEXT("unknown slot '%s'"), *Slot));
			return nullptr;
		}

		double Multiplier = 1.0;
		if (JsonHas(Object, TEXT("converter_multiplier"))
			&& (!JsonNumber(Object, TEXT("converter_multiplier"), Multiplier) || !FMath::IsFinite(Multiplier) || Multiplier <= 0.0))
		{
			LogSkip(File.FileName, TEXT("converter_multiplier must be a number above 0"));
			return nullptr;
		}

		UAstrosolEquipmentDefinition* Piece = NewObject<UAstrosolEquipmentDefinition>(Outer, NAME_None, RF_Transient);
		if (!Piece)
		{
			LogSkip(File.FileName, TEXT("could not create an equipment definition"));
			return nullptr;
		}
		Piece->PieceKey = MakePieceKey(File.Id, Object);
		Piece->Name = Name;
		Piece->Blurb = JsonString(Object, TEXT("description"));
		Piece->Picture = NormalizeIcon(JsonString(Object, TEXT("icon")));
		Piece->Slot = FName(*Slot);
		Piece->ConverterMultiplier = static_cast<float>(Multiplier);
		Piece->SuitInsulation = static_cast<float>(JsonNumberOr(Object, TEXT("suit_thermal_insulation"), 0.0));
		Piece->SuitRadiationResistance = static_cast<float>(JsonNumberOr(Object, TEXT("suit_radiation_resistance"), 0.0));
		Piece->JetBurnSeconds = static_cast<float>(JsonNumberOr(Object, TEXT("jet_burn_seconds"), 0.0));
		Piece->JetThrust = static_cast<float>(JsonNumberOr(Object, TEXT("jet_thrust"), 0.0));
		Piece->JetMaxClimbSpeed = static_cast<float>(JsonNumberOr(Object, TEXT("jet_max_climb_speed"), 0.0));
		Piece->HydrogenTankSeconds = static_cast<float>(JsonNumberOr(Object, TEXT("hydrogen_tank_seconds"), 0.0));
		return Piece;
	}

	UAstrosolRecipeDefinition* RecipeFromJson(UObject* Outer, const FPendingFile& File, const TSharedPtr<FJsonObject>& Object, const FString& Text)
	{
		const FString Name = JsonString(Object, TEXT("name"));
		if (Name.IsEmpty())
		{
			LogSkip(File.FileName, TEXT("missing required field name"));
			return nullptr;
		}

		const int32 Tier = static_cast<int32>(JsonNumberOr(Object, TEXT("tier"), 0.0));
		if (Tier < 0 || Tier > 4)
		{
			LogSkip(File.FileName, FString::Printf(TEXT("bad tier %d"), Tier));
			return nullptr;
		}

		UAstrosolRecipeDefinition* Recipe = NewObject<UAstrosolRecipeDefinition>(Outer, NAME_None, RF_Transient);
		if (!Recipe)
		{
			LogSkip(File.FileName, TEXT("could not create a recipe definition"));
			return nullptr;
		}
		Recipe->PieceKey = MakePieceKey(File.Id, Object);
		Recipe->Title = Name;
		Recipe->Blurb = JsonString(Object, TEXT("description"));
		const FString Station = JsonString(Object, TEXT("station")).TrimStartAndEnd().ToLower();
		Recipe->Station = Station.IsEmpty() ? FName(TEXT("suit")) : FName(*Station);
		Recipe->Category = JsonString(Object, TEXT("category")).TrimStartAndEnd();
		Recipe->Group = FName(*JsonString(Object, TEXT("group")).TrimStartAndEnd());
		Recipe->bEnabled = JsonBool(Object, TEXT("enabled"), true);
		Recipe->Tier = static_cast<EAstrosolCraftTier>(static_cast<uint8>(Tier));
		Recipe->Seconds = static_cast<float>(JsonNumberOr(Object, TEXT("seconds"), 0.0));
		Recipe->Order = static_cast<int32>(JsonNumberOr(Object, TEXT("order"), 1000.0));
		if (!ReadAmountObject(Object, TEXT("inputs"), Recipe->Inputs, File.FileName)
			|| !ReadAmountObject(Object, TEXT("outputs"), Recipe->Outputs, File.FileName))
		{
			return nullptr;
		}
		TArray<FString> InputKeys;
		TArray<FString> OutputKeys;
		ExtractObjectKeys(Text, TEXT("inputs"), InputKeys);
		ExtractObjectKeys(Text, TEXT("outputs"), OutputKeys);
		ReorderAmounts(Recipe->Inputs, InputKeys);
		ReorderAmounts(Recipe->Outputs, OutputKeys);
		return Recipe;
	}
}

UAstrosolContentRegistry* UAstrosolContentRegistry::Get()
{
	using namespace AstrosolContentRegistryPrivate;
	FScopeLock Lock(&GLoadLock);
	if (!GRegistry)
	{
		if (!IsInGameThread())
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent registry"),
				TEXT("UAstrosolContentRegistry::Get"),
				TEXT("Content was requested off the game thread before it loaded"));
			return nullptr;
		}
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
	using namespace AstrosolContentRegistryPrivate;
	FScopeLock Lock(&GLoadLock);
	if (!GRegistry)
	{
		GRegistry = NewObject<UAstrosolContentRegistry>(GetTransientPackage(), TEXT("AstrosolContentRegistry"));
		if (!GRegistry)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent registry"),
				TEXT("UAstrosolContentRegistry::LoadAtStartup"),
				TEXT("Could not create the content registry"));
			return;
		}
		GRegistry->AddToRoot();
	}
	GRegistry->LoadAll();
}

FName UAstrosolContentRegistry::NormalizeKey(FName PieceKey) const
{
	if (PieceKey.IsNone())
	{
		return NAME_None;
	}
	FString Key = PieceKey.ToString();
	if (!Key.Contains(TEXT(":")))
	{
		Key = FString(TEXT("astrosol:")) + Key;
	}
	return FName(*Key);
}

void UAstrosolContentRegistry::RetireCurrentPieces()
{
	auto RetireMap = [this](auto& Map)
	{
		for (auto& Pair : Map)
		{
			if (Pair.Value)
			{
				RetiredPieces.Add(Pair.Value);
			}
		}
		Map.Reset();
	};
	RetireMap(Voxels);
	RetireMap(Items);
	RetireMap(Equipment);
	RetireMap(Recipes);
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
}

void UAstrosolContentRegistry::LoadAll()
{
	using namespace AstrosolContentRegistryPrivate;

	AstrosolGameConfig::LoadForGame();
	GTerrainReady.store(false);

	RetireCurrentPieces();
	RecipeOrder.Reset();
	ItemKeys.Reset();
	ItemIdByKey.Reset();
	RecipeIdByKey.Reset();
	RecipeKeys.Reset();
	CarryableIds.Reset();
	TerrainTable = FAstrosolTerrainTable();

	TSet<FName> UsedIds;
	const FString Root = ContentRoot();

	auto ClaimId = [&UsedIds](FName Key, const FString& FileName) -> bool
	{
		if (UsedIds.Contains(Key))
		{
			LogSkip(FileName, FString::Printf(TEXT("duplicate id %s"), *Key.ToString()));
			return false;
		}
		UsedIds.Add(Key);
		return true;
	};

	TArray<FPendingFile> Files;
	AstrosolUi::ResetScreens();
	// Templates sit in UI. Files in UI/Objects give a screen to things with no content file.
	CollectJsonFiles(Root / TEXT("UI"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonObject(File.Path, Json))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		if (FPaths::GetCleanFilename(FPaths::GetPath(File.Path)) == TEXT("Objects"))
		{
			ReadUi(MakePieceKey(File.Id, Json), Json);
		}
		else
		{
			AstrosolUi::AddTemplate(File.Id, Json);
		}
	}
	CollectJsonFiles(Root / TEXT("Voxels"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonObject(File.Path, Json))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		UAstrosolVoxelDefinition* Voxel = VoxelFromJson(this, File, Json);
		if (!Voxel || !ClaimId(Voxel->PieceKey, File.FileName))
		{
			continue;
		}
		RegisterVoxel(Voxel);
		ReadUi(Voxel->PieceKey, Json);
	}

	CollectJsonFiles(Root / TEXT("Items"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonObject(File.Path, Json))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		UAstrosolItemDefinition* Item = ItemFromJson(this, File, Json, false);
		if (!Item || !ClaimId(Item->PieceKey, File.FileName))
		{
			continue;
		}
		RegisterItem(Item);
		ReadUi(Item->PieceKey, Json);
	}

	CollectJsonFiles(Root / TEXT("Consumables"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonObject(File.Path, Json))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		UAstrosolItemDefinition* Item = ItemFromJson(this, File, Json, true);
		if (!Item || !ClaimId(Item->PieceKey, File.FileName))
		{
			continue;
		}
		RegisterItem(Item);
		ReadUi(Item->PieceKey, Json);
	}

	CollectJsonFiles(Root / TEXT("Equipment"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		if (!ReadJsonObject(File.Path, Json))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		UAstrosolEquipmentDefinition* Piece = EquipmentFromJson(this, File, Json);
		if (!Piece || !ClaimId(Piece->PieceKey, File.FileName))
		{
			continue;
		}
		RegisterEquipment(Piece);
		ReadUi(Piece->PieceKey, Json);
	}

	auto KeyExists = [this](FName Key) -> bool
	{
		return Voxels.Contains(Key) || Items.Contains(Key) || Equipment.Contains(Key);
	};

	TArray<FName> BadVoxels;
	for (const TPair<FName, TObjectPtr<UAstrosolVoxelDefinition>>& Pair : Voxels)
	{
		const UAstrosolVoxelDefinition* Voxel = Pair.Value.Get();
		if (Voxel && !Voxel->YieldItem.IsNone() && !KeyExists(Voxel->YieldItem))
		{
			LogSkip(ShortId(Pair.Key) + TEXT(".json"), FString::Printf(TEXT("unknown yield %s"), *Voxel->YieldItem.ToString()));
			BadVoxels.Add(Pair.Key);
		}
	}
	for (const FName Key : BadVoxels)
	{
		Voxels.Remove(Key);
		UsedIds.Remove(Key);
	}

	TSet<FName> UsedRecipeIds;
	CollectJsonFiles(Root / TEXT("Recipes"), Files);
	for (const FPendingFile& File : Files)
	{
		TSharedPtr<FJsonObject> Json;
		FString Text;
		if (!ReadJsonObject(File.Path, Json, &Text))
		{
			LogSkip(File.FileName, TEXT("invalid JSON"));
			continue;
		}
		UAstrosolRecipeDefinition* Recipe = RecipeFromJson(this, File, Json, Text);
		if (!Recipe)
		{
			continue;
		}
		if (UsedRecipeIds.Contains(Recipe->PieceKey))
		{
			LogSkip(File.FileName, FString::Printf(TEXT("duplicate recipe id %s"), *Recipe->PieceKey.ToString()));
			continue;
		}

		bool bUnknown = false;
		for (const FAstrosolRecipeAmount& Amount : Recipe->Inputs)
		{
			if (!KeyExists(Amount.PieceKey))
			{
				LogSkip(File.FileName, FString::Printf(TEXT("unknown input %s"), *Amount.PieceKey.ToString()));
				bUnknown = true;
				break;
			}
		}
		if (!bUnknown)
		{
			for (const FAstrosolRecipeAmount& Amount : Recipe->Outputs)
			{
				if (!KeyExists(Amount.PieceKey))
				{
					LogSkip(File.FileName, FString::Printf(TEXT("unknown output %s"), *Amount.PieceKey.ToString()));
					bUnknown = true;
					break;
				}
			}
		}
		if (bUnknown)
		{
			continue;
		}

		if (Recipe->Outputs.Num() > 0)
		{
			const FName OutputKey = Recipe->Outputs[0].PieceKey;
			if (const UAstrosolItemDefinition* Item = FindItem(OutputKey))
			{
				Recipe->Picture = Item->Picture;
			}
			else if (const UAstrosolEquipmentDefinition* Piece = FindEquipment(OutputKey))
			{
				Recipe->Picture = Piece->Picture;
			}
			else if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(OutputKey))
			{
				Recipe->Picture = Voxel->Picture;
			}
		}

		UsedRecipeIds.Add(Recipe->PieceKey);
		RegisterRecipe(Recipe);
	}

	RecipeOrder.Reset();
	Recipes.GetKeys(RecipeOrder);
	RecipeOrder.Sort([this](const FName& A, const FName& B)
	{
		const UAstrosolRecipeDefinition* Left = FindRecipeAsset(A);
		const UAstrosolRecipeDefinition* Right = FindRecipeAsset(B);
		const uint8 LeftTier = Left ? static_cast<uint8>(Left->Tier) : 0;
		const uint8 RightTier = Right ? static_cast<uint8>(Right->Tier) : 0;
		if (LeftTier != RightTier)
		{
			return LeftTier < RightTier;
		}
		const int32 LeftOrder = Left ? Left->Order : 1000;
		const int32 RightOrder = Right ? Right->Order : 1000;
		if (LeftOrder != RightOrder)
		{
			return LeftOrder < RightOrder;
		}
		return A.LexicalLess(B);
	});

	AssignItemIds();
	AssignRecipeIds();
	CacheUiStrings();
	BuildTerrainTable();
	++LoadGeneration;
	bLoaded = true;
	GTerrainReady.store(true);
}

void UAstrosolContentRegistry::AssignItemIds()
{
	TArray<FName> Keys;
	Voxels.GetKeys(Keys);
	{
		TArray<FName> ItemList;
		Items.GetKeys(ItemList);
		Keys.Append(ItemList);
		TArray<FName> EquipList;
		Equipment.GetKeys(EquipList);
		Keys.Append(EquipList);
	}
	Keys.Sort(FNameLexicalLess());

	ItemKeys.Reset();
	ItemKeys.Add(NAME_None);
	ItemIdByKey.Reset();
	for (const FName Key : Keys)
	{
		const uint16 Next = static_cast<uint16>(ItemKeys.Num());
		if (Next == 0)
		{
			break;
		}
		ItemKeys.Add(Key);
		ItemIdByKey.Add(Key, static_cast<EAstrosolItemId>(Next));
		ItemIdByKey.Add(FName(*AstrosolContentRegistryPrivate::ShortId(Key)), static_cast<EAstrosolItemId>(Next));
	}
}

void UAstrosolContentRegistry::AssignRecipeIds()
{
	RecipeKeys.Reset();
	RecipeKeys.Add(NAME_None);
	RecipeIdByKey.Reset();
	for (const FName Key : RecipeOrder)
	{
		const uint16 Next = static_cast<uint16>(RecipeKeys.Num());
		RecipeKeys.Add(Key);
		RecipeIdByKey.Add(Key, static_cast<EAstrosolRecipeId>(Next));
		RecipeIdByKey.Add(FName(*AstrosolContentRegistryPrivate::ShortId(Key)), static_cast<EAstrosolRecipeId>(Next));
	}
}

void UAstrosolContentRegistry::CacheUiStrings()
{
	const int32 Count = ItemKeys.Num();
	DisplayNames.SetNum(Count);
	Blurbs.SetNum(Count);
	Pictures.SetNum(Count);
	VoxelPngs.SetNum(Count);
	IconPaths.SetNum(Count);
	MineSecondsById.SetNum(Count);
	RestoreById.SetNum(Count);
	UseKindById.SetNum(Count);
	YieldKeyById.SetNum(Count);
	YieldIdById.SetNum(Count);
	ConsumableById.SetNum(Count);
	PlaceableById.SetNum(Count);
	ToolById.SetNum(Count);
	SuitById.SetNum(Count);
	ToolMultiplierById.SetNum(Count);
	CarryableIds.Reset();

	for (int32 Index = 0; Index < Count; ++Index)
	{
		DisplayNames[Index].Reset();
		Blurbs[Index].Reset();
		Pictures[Index].Reset();
		VoxelPngs[Index].Reset();
		IconPaths[Index].Reset();
		MineSecondsById[Index] = 0.0f;
		RestoreById[Index] = 0.0f;
		UseKindById[Index] = NAME_None;
		YieldKeyById[Index] = NAME_None;
		YieldIdById[Index] = EAstrosolItemId::None;
		ConsumableById[Index] = 0;
		PlaceableById[Index] = 0;
		ToolById[Index] = 0;
		SuitById[Index] = 0;
		ToolMultiplierById[Index] = 1.0f;

		if (Index == 0)
		{
			continue;
		}

		const FName PieceKey = ItemKeys[Index];
		FString Name;
		FString BlurbText;
		FString PicturePath;

		if (const UAstrosolEquipmentDefinition* Piece = FindEquipment(PieceKey))
		{
			Name = Piece->Name;
			BlurbText = Piece->Blurb;
			PicturePath = Piece->Picture;
			ToolById[Index] = Piece->Slot == FName(TEXT("tool")) ? 1 : 0;
			SuitById[Index] = Piece->Slot == FName(TEXT("suit")) ? 1 : 0;
			ToolMultiplierById[Index] = Piece->ConverterMultiplier;
		}
		else if (const UAstrosolItemDefinition* Item = FindItem(PieceKey))
		{
			Name = Item->Name;
			BlurbText = Item->Blurb;
			PicturePath = Item->Picture;
			PlaceableById[Index] = Item->bPlaceable ? 1 : 0;
			if (const UAstrosolConsumableDefinition* Consumable = Cast<UAstrosolConsumableDefinition>(Item))
			{
				ConsumableById[Index] = 1;
				RestoreById[Index] = Consumable->RestoreAmount;
				UseKindById[Index] = Consumable->UseKind;
			}
		}
		else if (const UAstrosolVoxelDefinition* Voxel = FindVoxel(PieceKey))
		{
			Name = Voxel->Name;
			BlurbText = Voxel->Blurb;
			PicturePath = Voxel->Picture;
			PlaceableById[Index] = Voxel->bPlaceable ? 1 : 0;
			MineSecondsById[Index] = Voxel->MineSeconds;
			YieldKeyById[Index] = Voxel->YieldItem;
		}

		DisplayNames[Index] = Name;
		Blurbs[Index] = BlurbText;
		Pictures[Index] = PicturePath;
		if (PicturePath.EndsWith(TEXT(".png")))
		{
			VoxelPngs[Index] = PicturePath;
			IconPaths[Index] = FString();
		}
		else
		{
			VoxelPngs[Index] = FString();
			IconPaths[Index] = PicturePath;
		}

		const bool bAirOrBedrock = PieceKey == FName(TEXT("astrosol:air")) || PieceKey == FName(TEXT("astrosol:bedrock"));
		if (!bAirOrBedrock)
		{
			CarryableIds.Add(static_cast<EAstrosolItemId>(Index));
		}
	}

	for (int32 Index = 1; Index < Count; ++Index)
	{
		if (!YieldKeyById[Index].IsNone())
		{
			YieldIdById[Index] = ItemIdForKey(YieldKeyById[Index]);
		}
	}

	CarryableIds.Sort([this](EAstrosolItemId A, EAstrosolItemId B)
	{
		return DisplayNames[static_cast<int32>(A)] < DisplayNames[static_cast<int32>(B)];
	});
}

void UAstrosolContentRegistry::BuildTerrainTable()
{
	using namespace AstrosolContentRegistryPrivate;

	TerrainTable = FAstrosolTerrainTable();
	TArray<UAstrosolVoxelDefinition*> VoxelList;
	for (const TPair<FName, TObjectPtr<UAstrosolVoxelDefinition>>& Pair : Voxels)
	{
		if (Pair.Value)
		{
			VoxelList.Add(Pair.Value.Get());
		}
	}
	VoxelList.Sort([](const UAstrosolVoxelDefinition& A, const UAstrosolVoxelDefinition& B)
	{
		return A.PieceKey.LexicalLess(B.PieceKey);
	});

	TMap<int32, FName> SlotOwner;
	auto ClaimSlot = [&](int32 Slot, FName Key, const FString& Why) -> bool
	{
		if (Slot < 0 || Slot >= FAstrosolTerrainTable::MaxMaterials)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent material slot"),
				TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
				FString::Printf(TEXT("%s slot %d is outside 0..255"), *Key.ToString(), Slot));
			return false;
		}
		if (const FName* Owner = SlotOwner.Find(Slot))
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent material slot"),
				TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
				FString::Printf(TEXT("%s wants slot %d already used by %s"), *Key.ToString(), Slot, *Owner->ToString()));
			return false;
		}
		SlotOwner.Add(Slot, Key);
		return true;
	};

	UAstrosolVoxelDefinition* IceVoxel = nullptr;
	UAstrosolVoxelDefinition* BedrockVoxel = nullptr;
	for (UAstrosolVoxelDefinition* Voxel : VoxelList)
	{
		if (Voxel->Kind == FName(TEXT("ice")))
		{
			if (IceVoxel)
			{
				AstrosolLogFailure(
					TEXT("AstrosolContent ice"),
					TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
					FString::Printf(TEXT("%s is a second ice voxel; %s keeps slot 1"), *Voxel->PieceKey.ToString(), *IceVoxel->PieceKey.ToString()));
				Voxel->MaterialSlot = INDEX_NONE;
				continue;
			}
			IceVoxel = Voxel;
		}
		else if (Voxel->Kind == FName(TEXT("bedrock")))
		{
			if (BedrockVoxel)
			{
				AstrosolLogFailure(
					TEXT("AstrosolContent bedrock"),
					TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
					FString::Printf(TEXT("%s is a second bedrock voxel; %s keeps slot 2"), *Voxel->PieceKey.ToString(), *BedrockVoxel->PieceKey.ToString()));
				Voxel->MaterialSlot = INDEX_NONE;
				continue;
			}
			BedrockVoxel = Voxel;
		}
	}

	if (!IceVoxel)
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent ice"),
			TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
			TEXT("No ice voxel was loaded, so material slot 1 stays empty"));
	}
	else
	{
		ClaimSlot(FAstrosolTerrainTable::IceIndex, IceVoxel->PieceKey, TEXT("ice"));
		IceVoxel->MaterialSlot = FAstrosolTerrainTable::IceIndex;
	}

	if (!BedrockVoxel)
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent bedrock"),
			TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
			TEXT("No bedrock voxel was loaded, so material slot 2 stays empty"));
	}
	else
	{
		ClaimSlot(FAstrosolTerrainTable::BedrockIndex, BedrockVoxel->PieceKey, TEXT("bedrock"));
		BedrockVoxel->MaterialSlot = FAstrosolTerrainTable::BedrockIndex;
	}

	for (UAstrosolVoxelDefinition* Voxel : VoxelList)
	{
		if (Voxel->Kind == FName(TEXT("air")) || Voxel->Kind == FName(TEXT("ice")) || Voxel->Kind == FName(TEXT("bedrock")))
		{
			continue;
		}
		if (Voxel->MaterialSlot != INDEX_NONE)
		{
			if (!ClaimSlot(Voxel->MaterialSlot, Voxel->PieceKey, TEXT("explicit")))
			{
				Voxel->MaterialSlot = INDEX_NONE;
			}
		}
	}

	int32 NextSlot = 0;
	for (UAstrosolVoxelDefinition* Voxel : VoxelList)
	{
		if (Voxel->Kind == FName(TEXT("air")) || Voxel->MaterialSlot != INDEX_NONE)
		{
			continue;
		}
		while (NextSlot < FAstrosolTerrainTable::MaxMaterials && SlotOwner.Contains(NextSlot))
		{
			++NextSlot;
		}
		if (NextSlot >= FAstrosolTerrainTable::MaxMaterials)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent material slot"),
				TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
				FString::Printf(TEXT("%s has no free material slot below 256"), *Voxel->PieceKey.ToString()));
			continue;
		}
		ClaimSlot(NextSlot, Voxel->PieceKey, TEXT("auto"));
		Voxel->MaterialSlot = NextSlot;
		++NextSlot;
	}

	int32 MaxIndex = 0;
	for (const TPair<int32, FName>& Pair : SlotOwner)
	{
		MaxIndex = FMath::Max(MaxIndex, Pair.Key);
	}
	const int32 Size = SlotOwner.Num() > 0 ? MaxIndex + 1 : 0;
	TerrainTable.Keys.SetNum(Size);
	TerrainTable.Kinds.SetNum(Size);
	TerrainTable.MaterialPaths.SetNum(Size);
	for (int32 Index = 0; Index < Size; ++Index)
	{
		TerrainTable.Keys[Index] = NAME_None;
		TerrainTable.Kinds[Index] = FAstrosolTerrainTable::EKind::None;
		TerrainTable.MaterialPaths[Index] = FString();
	}

	for (UAstrosolVoxelDefinition* Voxel : VoxelList)
	{
		if (Voxel->MaterialSlot == INDEX_NONE || !TerrainTable.Keys.IsValidIndex(Voxel->MaterialSlot))
		{
			continue;
		}
		TerrainTable.Keys[Voxel->MaterialSlot] = Voxel->PieceKey;
		TerrainTable.MaterialPaths[Voxel->MaterialSlot] = Voxel->Material;
		TerrainTable.IndexByKey.Add(Voxel->PieceKey, Voxel->MaterialSlot);
		if (Voxel->Kind == FName(TEXT("host")))
		{
			TerrainTable.Kinds[Voxel->MaterialSlot] = FAstrosolTerrainTable::EKind::Host;
		}
		else if (Voxel->Kind == FName(TEXT("ore")))
		{
			TerrainTable.Kinds[Voxel->MaterialSlot] = FAstrosolTerrainTable::EKind::Ore;
		}
		else if (Voxel->Kind == FName(TEXT("ice")))
		{
			TerrainTable.Kinds[Voxel->MaterialSlot] = FAstrosolTerrainTable::EKind::Ice;
		}
		else if (Voxel->Kind == FName(TEXT("bedrock")))
		{
			TerrainTable.Kinds[Voxel->MaterialSlot] = FAstrosolTerrainTable::EKind::Bedrock;
		}
	}

	const FString LayersPath = ContentRoot() / TEXT("layers.json");
	TSharedPtr<FJsonObject> LayersJson;
	if (!ReadJsonObject(LayersPath, LayersJson))
	{
		AstrosolLogFailure(
			TEXT("AstrosolContent layers"),
			TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
			TEXT("assets/content/layers.json is missing or invalid"));
	}
	else
	{
		const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
		if (!LayersJson->TryGetArrayField(TEXT("layers"), Rows) || !Rows)
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent layers"),
				TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
				TEXT("layers.json has no layers list"));
		}
		else
		{
			float PreviousEnd = -1.0f;
			for (int32 Index = 0; Index < Rows->Num(); ++Index)
			{
				const TSharedPtr<FJsonObject> Row = (*Rows)[Index].IsValid() ? (*Rows)[Index]->AsObject() : nullptr;
				if (!Row.IsValid())
				{
					AstrosolLogFailure(
						TEXT("AstrosolContent layers"),
						TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
						FString::Printf(TEXT("layers.json entry %d is not an object"), Index));
					continue;
				}
				FString VoxelId = JsonString(Row, TEXT("voxel"));
				if (VoxelId.IsEmpty())
				{
					AstrosolLogFailure(
						TEXT("AstrosolContent layers"),
						TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
						FString::Printf(TEXT("layers.json entry %d has no voxel"), Index));
					continue;
				}
				if (!VoxelId.Contains(TEXT(":")))
				{
					VoxelId = FString(TEXT("astrosol:")) + VoxelId;
				}
				const FName VoxelKey(*VoxelId);
				const UAstrosolVoxelDefinition* Host = FindVoxel(VoxelKey);
				if (!Host || Host->Kind != FName(TEXT("host")))
				{
					AstrosolLogFailure(
						TEXT("AstrosolContent layers"),
						TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
						FString::Printf(TEXT("layers.json entry %d voxel %s is not a known host"), Index, *VoxelId));
					continue;
				}
				const float EndDepth = static_cast<float>(JsonNumberOr(Row, TEXT("end_depth"), 0.0));
				if (EndDepth <= PreviousEnd)
				{
					AstrosolLogFailure(
						TEXT("AstrosolContent layers"),
						TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
						FString::Printf(TEXT("layers.json entry %d end_depth %.3f is not below the previous end"), Index, EndDepth));
					continue;
				}
				FAstrosolHostLayer Layer;
				Layer.Key = VoxelKey;
				Layer.MaterialIndex = TerrainTable.IndexFor(VoxelKey);
				Layer.EndDepth = EndDepth;
				Layer.bOres = JsonBool(Row, TEXT("ores"), true);
				TerrainTable.Layers.Add(Layer);
				PreviousEnd = EndDepth;
			}
		}
	}

	struct FOreSort
	{
		UAstrosolVoxelDefinition* Voxel = nullptr;
	};
	TArray<FOreSort> OreRows;
	for (UAstrosolVoxelDefinition* Voxel : VoxelList)
	{
		if (Voxel->Kind == FName(TEXT("ore")) && Voxel->bHasSpawn && Voxel->MaterialSlot != INDEX_NONE)
		{
			OreRows.Add({ Voxel });
		}
	}
	OreRows.Sort([](const FOreSort& A, const FOreSort& B)
	{
		if (A.Voxel->SpawnOrder != B.Voxel->SpawnOrder)
		{
			return A.Voxel->SpawnOrder < B.Voxel->SpawnOrder;
		}
		return A.Voxel->PieceKey.LexicalLess(B.Voxel->PieceKey);
	});

	const float CommonShare = OreShareFromConfig(TEXT("ore_rarity_10_percent"), 37.5f);
	const float RareShare = OreShareFromConfig(TEXT("ore_rarity_1_percent"), 5.36f);
	float SpawnMultiplier = AstrosolGameConfig::GetFloat(TEXT("ore_spawn_multiplier"), 6.0f);
	if (!FMath::IsFinite(SpawnMultiplier) || SpawnMultiplier < 0.0f)
	{
		AstrosolLogFailure(TEXT("AstrosolContent ore multiplier"), TEXT("UAstrosolContentRegistry::BuildTerrainTable"),
			FString::Printf(TEXT("ore_spawn_multiplier %.3f is below 0 or not a number; using 6"), SpawnMultiplier));
		SpawnMultiplier = 6.0f;
	}

	for (const FOreSort& Row : OreRows)
	{
		UAstrosolVoxelDefinition* Voxel = Row.Voxel;
		FAstrosolOreSpawn Ore;
		Ore.Key = Voxel->PieceKey;
		Ore.MaterialIndex = Voxel->MaterialSlot;
		Ore.MinDepth = Voxel->SpawnMinDepth;
		Ore.MaxDepth = Voxel->SpawnMaxDepth;
		// May pass 1, so the multiplier can make up for a low curve. OreSiteHit caps the result.
		Ore.SiteShare = SiteShareForRarity(Voxel->SpawnRarity, CommonShare, RareShare) * SpawnMultiplier;
		Ore.Salt = Voxel->SpawnSalt != INDEX_NONE ? Voxel->SpawnSalt : SaltFromId(ShortId(Voxel->PieceKey));
		for (const FAstrosolVoxelCurvePoint& Point : Voxel->SpawnCurve)
		{
			FAstrosolOreCurvePoint CurvePoint;
			CurvePoint.Depth = Point.Depth;
			CurvePoint.Percent = Point.Percent;
			Ore.Curve.Add(CurvePoint);
		}
		TerrainTable.Ores.Add(Ore);
	}
}

const UAstrosolVoxelDefinition* UAstrosolContentRegistry::FindVoxel(FName PieceKey) const
{
	const TObjectPtr<UAstrosolVoxelDefinition>* Found = Voxels.Find(NormalizeKey(PieceKey));
	return Found ? Found->Get() : nullptr;
}

const UAstrosolItemDefinition* UAstrosolContentRegistry::FindItem(FName PieceKey) const
{
	const TObjectPtr<UAstrosolItemDefinition>* Found = Items.Find(NormalizeKey(PieceKey));
	return Found ? Found->Get() : nullptr;
}

const UAstrosolConsumableDefinition* UAstrosolContentRegistry::FindConsumable(FName PieceKey) const
{
	return Cast<UAstrosolConsumableDefinition>(FindItem(PieceKey));
}

const UAstrosolEquipmentDefinition* UAstrosolContentRegistry::FindEquipment(FName PieceKey) const
{
	const TObjectPtr<UAstrosolEquipmentDefinition>* Found = Equipment.Find(NormalizeKey(PieceKey));
	return Found ? Found->Get() : nullptr;
}

const UAstrosolRecipeDefinition* UAstrosolContentRegistry::FindRecipeAsset(FName PieceKey) const
{
	const TObjectPtr<UAstrosolRecipeDefinition>* Found = Recipes.Find(NormalizeKey(PieceKey));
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
	const int32 Index = static_cast<int32>(Id);
	return ItemKeys.IsValidIndex(Index) ? ItemKeys[Index] : NAME_None;
}

EAstrosolItemId UAstrosolContentRegistry::ItemIdForKey(FName PieceKey) const
{
	if (PieceKey.IsNone())
	{
		return EAstrosolItemId::None;
	}
	if (const EAstrosolItemId* Found = ItemIdByKey.Find(PieceKey))
	{
		return *Found;
	}
	if (const EAstrosolItemId* Found = ItemIdByKey.Find(NormalizeKey(PieceKey)))
	{
		return *Found;
	}
	return EAstrosolItemId::None;
}

FName UAstrosolContentRegistry::KeyForRecipeId(EAstrosolRecipeId RecipeId) const
{
	const int32 Index = static_cast<int32>(RecipeId);
	return RecipeKeys.IsValidIndex(Index) ? RecipeKeys[Index] : NAME_None;
}

EAstrosolRecipeId UAstrosolContentRegistry::RecipeIdForKey(FName PieceKey) const
{
	if (PieceKey.IsNone())
	{
		return EAstrosolRecipeId::None;
	}
	if (const EAstrosolRecipeId* Found = RecipeIdByKey.Find(PieceKey))
	{
		return *Found;
	}
	if (const EAstrosolRecipeId* Found = RecipeIdByKey.Find(NormalizeKey(PieceKey)))
	{
		return *Found;
	}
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
	const int32 Index = static_cast<int32>(Id);
	return ConsumableById.IsValidIndex(Index) && ConsumableById[Index] != 0;
}

bool UAstrosolContentRegistry::IsPlaceable(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return PlaceableById.IsValidIndex(Index) && PlaceableById[Index] != 0;
}

bool UAstrosolContentRegistry::CanEquipInConverterSlot(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return ToolById.IsValidIndex(Index) && ToolById[Index] != 0;
}

bool UAstrosolContentRegistry::CanEquipInSuitSlot(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return SuitById.IsValidIndex(Index) && SuitById[Index] != 0;
}

float UAstrosolContentRegistry::MineSeconds(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return MineSecondsById.IsValidIndex(Index) ? MineSecondsById[Index] : 0.0f;
}

float UAstrosolContentRegistry::ConsumableRestore(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return RestoreById.IsValidIndex(Index) ? RestoreById[Index] : 0.0f;
}

FName UAstrosolContentRegistry::ConsumableUseKind(EAstrosolItemId Id) const
{
	const int32 Index = static_cast<int32>(Id);
	return UseKindById.IsValidIndex(Index) ? UseKindById[Index] : NAME_None;
}

float UAstrosolContentRegistry::ConverterMultiplier(EAstrosolItemId ToolId) const
{
	const int32 Index = static_cast<int32>(ToolId);
	if (ToolById.IsValidIndex(Index) && ToolById[Index] != 0)
	{
		return ToolMultiplierById[Index];
	}
	return 1.0f;
}

FName UAstrosolContentRegistry::YieldItemKey(EAstrosolItemId VoxelId) const
{
	const int32 Index = static_cast<int32>(VoxelId);
	return YieldKeyById.IsValidIndex(Index) ? YieldKeyById[Index] : NAME_None;
}

EAstrosolItemId UAstrosolContentRegistry::YieldItemId(EAstrosolItemId VoxelId) const
{
	const int32 Index = static_cast<int32>(VoxelId);
	return YieldIdById.IsValidIndex(Index) ? YieldIdById[Index] : EAstrosolItemId::None;
}

void UAstrosolContentRegistry::GetAllItems(TArray<EAstrosolItemId>& OutIds) const
{
	OutIds = CarryableIds;
}

const FAstrosolTerrainTable& UAstrosolContentRegistry::GetTerrainTable() const
{
	return TerrainTable;
}

const FAstrosolTerrainTable& AstrosolTerrainMaterials::Get()
{
	using namespace AstrosolContentRegistryPrivate;
	if (GTerrainReady.load())
	{
		if (GRegistry)
		{
			return GRegistry->GetTerrainTable();
		}
	}

	if (!IsInGameThread())
	{
		static std::atomic<bool> bLoggedWorkerMiss{false};
		if (!bLoggedWorkerMiss.exchange(true))
		{
			AstrosolLogFailure(
				TEXT("AstrosolContent terrain"),
				TEXT("AstrosolTerrainMaterials::Get"),
				TEXT("Terrain materials were requested on a worker before content loaded"));
		}
		return GEmptyTerrainTable;
	}

	if (UAstrosolContentRegistry* Registry = UAstrosolContentRegistry::Get())
	{
		return Registry->GetTerrainTable();
	}
	return GEmptyTerrainTable;
}
