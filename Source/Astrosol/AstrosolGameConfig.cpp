#include "AstrosolGameConfig.h"

#include "Astrosol.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace AstrosolGameConfig
{
	namespace
	{
		const TCHAR* FallbackVersion = TEXT("v0.0.31");
		constexpr int32 FallbackConfigSeed = 0;

		bool bLoaded = false;
		FString DisplayVersion = FallbackVersion;
		int32 ConfigSeed = FallbackConfigSeed;
		int32 WorldSeed = 1;
		TMap<FString, FString> Values;
		TMap<FString, TMap<FString, TArray<TPair<FString, FString>>>> FileSections;

		const TCHAR* ConfigFiles[] = {
			TEXT("game.cfg"),
			TEXT("controls.cfg"),
			TEXT("player.cfg"),
			TEXT("mining.cfg"),
			TEXT("sky.cfg"),
			TEXT("new_game.cfg"),
			TEXT("temperature.cfg"),
			TEXT("radiation.cfg"),
			TEXT("light.cfg"),
			TEXT("audio.cfg"),
			TEXT("world_generation.cfg"),
			TEXT("caves.cfg"),
			TEXT("ores.cfg"),
			TEXT("terrain_shadow.cfg"),
			TEXT("rocks.cfg"),
			TEXT("meteors.cfg"),
			TEXT("dust.cfg"),
			TEXT("drop_pod.cfg"),
			TEXT("inventory.cfg"),
			TEXT("ui.cfg"),
			TEXT("suit.cfg"),
			TEXT("jump_jet.cfg"),
			TEXT("footprints.cfg"),
			TEXT("debug.cfg"),
			TEXT("machines.cfg"),
			TEXT("rooms.cfg"),
			TEXT("save.cfg"),
		};

		FString ConfigPath(const TCHAR* FileName)
		{
			return FPaths::ProjectConfigDir() / FileName;
		}

		FString TrimValue(FString Value)
		{
			Value.TrimStartAndEndInline();
			if (Value.Len() >= 2)
			{
				const TCHAR First = Value[0];
				const TCHAR Last = Value[Value.Len() - 1];
				if ((First == TCHAR('"') && Last == TCHAR('"')) || (First == TCHAR('\'') && Last == TCHAR('\'')))
				{
					Value = Value.Mid(1, Value.Len() - 2);
					Value.TrimStartAndEndInline();
				}
			}
			return Value;
		}

		FString WithVersionPrefix(const FString& Raw)
		{
			if (Raw.StartsWith(TEXT("v")) || Raw.StartsWith(TEXT("V")))
			{
				return Raw;
			}
			return FString(TEXT("v")) + Raw;
		}

		int32 RollWorldSeed()
		{
			const int32 Mixed =
				(FMath::Rand() << 16) ^
				FMath::Rand() ^
				static_cast<int32>(FDateTime::UtcNow().GetTicks()) ^
				static_cast<int32>(FPlatformTime::Cycles());
			return Mixed == 0 ? 1 : Mixed;
		}

		void ApplySeedFromConfig()
		{
			if (ConfigSeed == 0)
			{
				WorldSeed = RollWorldSeed();
			}
			else
			{
				WorldSeed = ConfigSeed;
			}
		}

		void StoreValue(const FString& Section, const FString& Key, const FString& Value)
		{
			const FString LowerKey = Key.ToLower();
			Values.Add(LowerKey, Value);
			if (!Section.IsEmpty())
			{
				Values.Add(Section + TEXT(".") + LowerKey, Value);
				Values.Add(Section + TEXT("_") + LowerKey, Value);
			}
		}

		void ParseConfigText(const FString& FileName, const FString& Text)
		{
			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines, false);
			FString CurrentSection;
			TMap<FString, TArray<TPair<FString, FString>>>& Sections = FileSections.FindOrAdd(FileName.ToLower());
			for (FString Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (Line.IsEmpty() || Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#")))
				{
					continue;
				}
				if (Line.StartsWith(TEXT("[")) && Line.EndsWith(TEXT("]")) && Line.Len() >= 2)
				{
					CurrentSection = Line.Mid(1, Line.Len() - 2);
					CurrentSection.TrimStartAndEndInline();
					CurrentSection.ToLowerInline();
					continue;
				}

				FString Key;
				FString Value;
				if (!Line.Split(TEXT("="), &Key, &Value))
				{
					continue;
				}
				Key.TrimStartAndEndInline();
				Value = TrimValue(Value);
				if (Key.IsEmpty())
				{
					AstrosolLogFailure(
						TEXT("AstrosolGameConfig key"),
						TEXT("AstrosolGameConfig::ParseConfigText"),
						FString::Printf(TEXT("%s has an empty key"), *FileName));
					continue;
				}
				StoreValue(CurrentSection, Key, Value);
				Sections.FindOrAdd(CurrentSection).Add(TPair<FString, FString>(Key, Value));
			}
		}

		void ReadConfigFile(const TCHAR* FileName)
		{
			const FString Path = ConfigPath(FileName);
			if (!IFileManager::Get().FileExists(*Path))
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig missing"),
					TEXT("AstrosolGameConfig::ReadConfigFile"),
					FString::Printf(TEXT("Could not find %s"), *Path));
				return;
			}

			FString Text;
			if (!FFileHelper::LoadFileToString(Text, *Path))
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig read"),
					TEXT("AstrosolGameConfig::ReadConfigFile"),
					FString::Printf(TEXT("Could not read %s"), *Path));
				return;
			}

			ParseConfigText(FileName, Text);
		}

		FString FindValue(const TCHAR* Key)
		{
			const FString* Found = Values.Find(FString(Key).ToLower());
			return Found ? *Found : FString();
		}

		void ReadAllConfigFiles()
		{
			Values.Reset();
			FileSections.Reset();
			DisplayVersion = FallbackVersion;
			ConfigSeed = FallbackConfigSeed;
			for (const TCHAR* FileName : ConfigFiles)
			{
				ReadConfigFile(FileName);
			}

			const FString Version = FindValue(TEXT("version"));
			if (Version.IsEmpty())
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig version"),
					TEXT("AstrosolGameConfig::ReadAllConfigFiles"),
					TEXT("Config/game.cfg has no readable version; using v0.0.31"));
				DisplayVersion = FallbackVersion;
			}
			else
			{
				DisplayVersion = WithVersionPrefix(Version);
			}

			const FString SeedText = FindValue(TEXT("world_seed"));
			if (SeedText.IsEmpty() || (!SeedText.IsNumeric() && !(SeedText.StartsWith(TEXT("-")) && SeedText.Mid(1).IsNumeric())))
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig seed"),
					TEXT("AstrosolGameConfig::ReadAllConfigFiles"),
					TEXT("Config/game.cfg has no readable world_seed; rolling a new seed"));
				ConfigSeed = FallbackConfigSeed;
			}
			else
			{
				ConfigSeed = FCString::Atoi(*SeedText);
			}
		}

		FKey KeyFromName(const FString& Raw)
		{
			FString Name = Raw;
			Name.TrimStartAndEndInline();
			if (Name.Equals(TEXT("mouse_left"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("LeftMouseButton"), ESearchCase::IgnoreCase))
			{
				return EKeys::LeftMouseButton;
			}
			if (Name.Equals(TEXT("mouse_right"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("RightMouseButton"), ESearchCase::IgnoreCase))
			{
				return EKeys::RightMouseButton;
			}
			if (Name.Equals(TEXT("mouse_middle"), ESearchCase::IgnoreCase)) return EKeys::MiddleMouseButton;
			if (Name.Equals(TEXT("Shift"), ESearchCase::IgnoreCase)) return EKeys::LeftShift;
			if (Name.Equals(TEXT("Ctrl"), ESearchCase::IgnoreCase)) return EKeys::LeftControl;
			if (Name.Equals(TEXT("Alt"), ESearchCase::IgnoreCase)) return EKeys::LeftAlt;
			if (Name.Equals(TEXT("Space"), ESearchCase::IgnoreCase) || Name.Equals(TEXT("SpaceBar"), ESearchCase::IgnoreCase))
			{
				return EKeys::SpaceBar;
			}
			if (Name.Len() == 1 && FChar::IsDigit(Name[0]))
			{
				static const FKey DigitKeys[] = {
					EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
					EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine
				};
				return DigitKeys[Name[0] - TCHAR('0')];
			}

			const FKey Key(*Name);
			if (!Key.IsValid())
			{
				return EKeys::Invalid;
			}
			return Key;
		}
	}

	void LoadForGame()
	{
		ReadAllConfigFiles();
		ApplySeedFromConfig();
		bLoaded = true;
	}

	FString GetDisplayVersion()
	{
		if (!bLoaded)
		{
			LoadForGame();
		}
		return DisplayVersion;
	}

	int32 GetWorldSeed()
	{
		if (!bLoaded)
		{
			LoadForGame();
		}
		return WorldSeed;
	}

	float GetFloat(const TCHAR* Key, float Fallback)
	{
		if (!bLoaded)
		{
			LoadForGame();
		}
		const FString* Found = Values.Find(FString(Key).ToLower());
		if (!Found)
		{
			return Fallback;
		}
		bool bLooksNumeric = Found->Len() > 0;
		for (int32 Index = 0; Index < Found->Len(); ++Index)
		{
			const TCHAR Char = (*Found)[Index];
			if (!(FChar::IsDigit(Char) || Char == TCHAR('.') || Char == TCHAR('-') || Char == TCHAR('+')))
			{
				bLooksNumeric = false;
				break;
			}
		}
		if (!bLooksNumeric)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig float"),
				TEXT("AstrosolGameConfig::GetFloat"),
				FString::Printf(TEXT("%s '%s' is not a number"), Key, **Found));
			return Fallback;
		}
		return FCString::Atof(**Found);
	}

	int32 GetInt(const TCHAR* Key, int32 Fallback)
	{
		if (!bLoaded)
		{
			LoadForGame();
		}
		const FString* Found = Values.Find(FString(Key).ToLower());
		if (!Found)
		{
			return Fallback;
		}
		if (!Found->IsNumeric() && !(Found->StartsWith(TEXT("-")) && Found->Mid(1).IsNumeric()))
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig int"),
				TEXT("AstrosolGameConfig::GetInt"),
				FString::Printf(TEXT("%s '%s' is not an integer"), Key, **Found));
			return Fallback;
		}
		return FCString::Atoi(**Found);
	}

	FString GetString(const TCHAR* Key, const FString& Fallback)
	{
		if (!bLoaded)
		{
			LoadForGame();
		}
		const FString* Found = Values.Find(FString(Key).ToLower());
		return Found ? *Found : Fallback;
	}

	FLinearColor GetColor(const TCHAR* Key, const FLinearColor& Fallback)
	{
		const FString Raw = GetString(Key, FString());
		if (Raw.IsEmpty())
		{
			return Fallback;
		}

		FString Body = Raw;
		Body.TrimStartAndEndInline();
		if (Body.StartsWith(TEXT("Color(")) && Body.EndsWith(TEXT(")")))
		{
			Body = Body.Mid(6, Body.Len() - 7);
		}

		TArray<FString> Parts;
		Body.ParseIntoArray(Parts, TEXT(","), true);
		if (Parts.Num() < 3)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig color"),
				TEXT("AstrosolGameConfig::GetColor"),
				FString::Printf(TEXT("%s '%s' is not a Color(r, g, b, a)"), Key, *Raw));
			return Fallback;
		}

		const float R = FCString::Atof(*Parts[0]);
		const float G = FCString::Atof(*Parts[1]);
		const float B = FCString::Atof(*Parts[2]);
		const float A = Parts.Num() >= 4 ? FCString::Atof(*Parts[3]) : 1.0f;
		return FLinearColor(R, G, B, A);
	}

	FKey GetBind(const TCHAR* Action, const FKey& Fallback)
	{
		const FString Raw = GetString(Action, FString());
		if (Raw.IsEmpty())
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig bind"),
				TEXT("AstrosolGameConfig::GetBind"),
				FString::Printf(TEXT("Config/controls.cfg has no %s bind"), Action));
			return Fallback;
		}

		const FKey Key = KeyFromName(Raw);
		if (!Key.IsValid())
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig bind"),
				TEXT("AstrosolGameConfig::GetBind"),
				FString::Printf(TEXT("Config/controls.cfg %s '%s' is not a known key"), Action, *Raw));
			return Fallback;
		}
		return Key;
	}

	namespace
	{
		float GSavedSensitivity = 0.0f;
		bool bSavedSensitivityRead = false;
		const TCHAR* SensitivitySection = TEXT("Astrosol.Controls");
	}

	float GetMouseSensitivity()
	{
		if (!bSavedSensitivityRead && GConfig)
		{
			bSavedSensitivityRead = true;
			float Saved = 0.0f;
			if (GConfig->GetFloat(SensitivitySection, TEXT("MouseSensitivity"), Saved, GGameUserSettingsIni))
			{
				if (FMath::IsFinite(Saved) && Saved > 0.0f)
				{
					GSavedSensitivity = FMath::Clamp(Saved, MouseSensitivityMin, MouseSensitivityMax);
				}
				else
				{
					AstrosolLogFailure(TEXT("AstrosolGameConfig sensitivity"), TEXT("AstrosolGameConfig::GetMouseSensitivity"),
						TEXT("The saved mouse sensitivity is invalid, so mouse_sensitivity from Config/controls.cfg is used"));
				}
			}
		}
		return GSavedSensitivity > 0.0f ? GSavedSensitivity : FMath::Max(GetFloat(TEXT("mouse_sensitivity"), 1.0f), 0.01f);
	}

	void SetMouseSensitivity(float Value)
	{
		bSavedSensitivityRead = true;
		GSavedSensitivity = FMath::Clamp(Value, MouseSensitivityMin, MouseSensitivityMax);
	}

	void SaveMouseSensitivity()
	{
		if (!GConfig)
		{
			AstrosolLogFailure(TEXT("AstrosolGameConfig sensitivity"), TEXT("AstrosolGameConfig::SaveMouseSensitivity"),
				TEXT("No config cache, so mouse sensitivity lasts only for this run"));
			return;
		}
		if (GSavedSensitivity > 0.0f)
		{
			GConfig->SetFloat(SensitivitySection, TEXT("MouseSensitivity"), GSavedSensitivity, GGameUserSettingsIni);
			GConfig->Flush(false, GGameUserSettingsIni);
		}
	}

	void GetSection(const TCHAR* FileName, const TCHAR* Section, TArray<TPair<FString, FString>>& Out)
	{
		Out.Reset();
		if (!bLoaded)
		{
			LoadForGame();
		}
		if (!FileName || !Section)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig section"),
				TEXT("AstrosolGameConfig::GetSection"),
				TEXT("GetSection was given an empty file or section name"));
			return;
		}

		const TMap<FString, TArray<TPair<FString, FString>>>* Sections = FileSections.Find(FString(FileName).ToLower());
		if (!Sections)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameConfig section"),
				TEXT("AstrosolGameConfig::GetSection"),
				FString::Printf(TEXT("No loaded config file named %s"), FileName));
			return;
		}

		if (const TArray<TPair<FString, FString>>* Entries = Sections->Find(FString(Section).ToLower()))
		{
			Out = *Entries;
		}
	}
}
