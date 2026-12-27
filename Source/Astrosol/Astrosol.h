#pragma once

#include "CoreMinimal.h"

DECLARE_LOG_CATEGORY_EXTERN(LogAstrosol, Log, All);

/** Writes a named failure or surprise line to temp/game.log and the Unreal log. */
void AstrosolLogFailure(const TCHAR* RecordName, const FString& Where, const FString& Why);
