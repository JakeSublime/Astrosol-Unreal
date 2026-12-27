#include "Astrosol.h"
#include "Modules/ModuleManager.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Astrosol, "Astrosol");

DEFINE_LOG_CATEGORY(LogAstrosol);

void AstrosolLogFailure(const TCHAR* RecordName, const FString& Where, const FString& Why)
{
	const FString Line = FString::Printf(
		TEXT("%s | %s | where=%s | why=%s%s"),
		*FDateTime::Now().ToString(),
		RecordName,
		*Where,
		*Why,
		LINE_TERMINATOR);

	UE_LOG(LogAstrosol, Error, TEXT("%s"), *Line.TrimEnd());

	const FString GameLogDir = FPaths::ProjectDir() / TEXT("temp");
	const FString GameLogPath = GameLogDir / TEXT("game.log");
	IFileManager::Get().MakeDirectory(*GameLogDir, true);

	if (!FFileHelper::SaveStringToFile(Line, *GameLogPath, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append))
	{
		UE_LOG(LogAstrosol, Error, TEXT("AstrosolLogFailure could not write temp/game.log for record '%s'"), RecordName);
	}
}
