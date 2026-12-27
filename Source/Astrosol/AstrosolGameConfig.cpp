#include "AstrosolGameConfig.h"

#include "Astrosol.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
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

		FString ConfigPath()
		{
			return FPaths::ProjectConfigDir() / TEXT("game.cfg");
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

		void ParseConfigText(const FString& Text, bool& bFoundVersion, bool& bFoundSeed)
		{
			bFoundVersion = false;
			bFoundSeed = false;

			TArray<FString> Lines;
			Text.ParseIntoArrayLines(Lines, false);
			for (FString Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (Line.IsEmpty() || Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#")) || Line.StartsWith(TEXT("[")))
				{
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

				if (Key.Equals(TEXT("version"), ESearchCase::IgnoreCase))
				{
					if (Value.IsEmpty())
					{
						AstrosolLogFailure(
							TEXT("AstrosolGameConfig version"),
							TEXT("AstrosolGameConfig::ParseConfigText"),
							TEXT("Config/game.cfg has an empty version"));
					}
					else
					{
						DisplayVersion = WithVersionPrefix(Value);
						bFoundVersion = true;
					}
				}
				else if (Key.Equals(TEXT("world_seed"), ESearchCase::IgnoreCase))
				{
					if (!Value.IsNumeric() && !(Value.StartsWith(TEXT("-")) && Value.Mid(1).IsNumeric()))
					{
						AstrosolLogFailure(
							TEXT("AstrosolGameConfig seed"),
							TEXT("AstrosolGameConfig::ParseConfigText"),
							FString::Printf(TEXT("Config/game.cfg world_seed '%s' is not an integer"), *Value));
					}
					else
					{
						ConfigSeed = FCString::Atoi(*Value);
						bFoundSeed = true;
					}
				}
			}
		}

		void ReadConfigFile()
		{
			DisplayVersion = FallbackVersion;
			ConfigSeed = FallbackConfigSeed;

			const FString Path = ConfigPath();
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

			bool bFoundVersion = false;
			bool bFoundSeed = false;
			ParseConfigText(Text, bFoundVersion, bFoundSeed);

			if (!bFoundVersion)
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig version"),
					TEXT("AstrosolGameConfig::ReadConfigFile"),
					TEXT("Config/game.cfg has no readable version; using v0.0.31"));
				DisplayVersion = FallbackVersion;
			}
			if (!bFoundSeed)
			{
				AstrosolLogFailure(
					TEXT("AstrosolGameConfig seed"),
					TEXT("AstrosolGameConfig::ReadConfigFile"),
					TEXT("Config/game.cfg has no readable world_seed; rolling a new seed"));
				ConfigSeed = FallbackConfigSeed;
			}
		}
	}

	void LoadForGame()
	{
		ReadConfigFile();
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
}
