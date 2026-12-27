#include "AstrosolGameMode.h"
#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolGameConfig.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"

namespace AstrosolGameMode
{
	void ApplyUnlockedFrameRate()
	{
		if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync")))
		{
			VSync->Set(1, ECVF_SetByProjectSetting);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode vsync"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("r.VSync console variable was not found"));
		}

		if (IConsoleVariable* MaxFps = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS")))
		{
			MaxFps->Set(0.0f, ECVF_SetByProjectSetting);
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode max fps"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("t.MaxFPS console variable was not found"));
		}

		if (GEngine)
		{
			GEngine->bSmoothFrameRate = false;
			GEngine->bUseFixedFrameRate = false;
			GEngine->FixedFrameRate = 0.0f;
		}

		UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
		if (!Settings)
		{
			AstrosolLogFailure(
				TEXT("AstrosolGameMode frame settings"),
				TEXT("AstrosolGameMode::ApplyUnlockedFrameRate"),
				TEXT("Game user settings were not available to keep v-sync on and unlock FPS"));
			return;
		}

		Settings->SetVSyncEnabled(true);
		Settings->SetFrameRateLimit(0.0f);
		Settings->ApplyNonResolutionSettings();
	}
}

AAstrosolGameMode::AAstrosolGameMode()
{
	DefaultPawnClass = AAstrosolCharacter::StaticClass();
	if (!DefaultPawnClass)
	{
		AstrosolLogFailure(
			TEXT("AstrosolGameMode default pawn"),
			TEXT("AAstrosolGameMode::AAstrosolGameMode"),
			TEXT("AAstrosolCharacter class was not available"));
	}
}

void AAstrosolGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	AstrosolGameConfig::LoadForGame();
	AstrosolGameMode::ApplyUnlockedFrameRate();
	Super::InitGame(MapName, Options, ErrorMessage);
}
