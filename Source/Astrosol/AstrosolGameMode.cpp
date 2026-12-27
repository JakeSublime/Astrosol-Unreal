#include "AstrosolGameMode.h"
#include "Astrosol.h"
#include "AstrosolCharacter.h"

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
