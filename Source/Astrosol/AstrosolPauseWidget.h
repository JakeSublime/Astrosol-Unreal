#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolPauseWidget.generated.h"

/** Pause menu. The character owns pausing and input. */
class UTextBlock;

UCLASS()
class ASTROSOL_API UAstrosolPauseWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Build();

private:
	UFUNCTION()
	void HandleSensitivity(float Value);
	UFUNCTION()
	void SaveSensitivity();

	UPROPERTY()
	TObjectPtr<UTextBlock> SensitivityText;
};
