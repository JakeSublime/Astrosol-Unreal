#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "AstrosolGameMode.generated.h"

UCLASS()
class ASTROSOL_API AAstrosolGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AAstrosolGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;

	// PROTECTED FIX: ranked voxel pool priorities. Keep this fix; see "Protected fixes" in GAME_RULES.md.
	// See AstrosolGameMode.cpp.
	void ApplyVoxelPoolPrioritiesBeforeCreate(bool bLogIfMissing);
};
