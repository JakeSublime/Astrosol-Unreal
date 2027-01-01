#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "AstrosolMainMenuWidget.generated.h"

class AAstrosolCharacter;

/** Startup menu: New Game, Load Game, dimmed Settings, and Exit. */
UCLASS()
class ASTROSOL_API UAstrosolMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetOwnerCharacter(AAstrosolCharacter* InCharacter);
	void Build();

private:
	TWeakObjectPtr<AAstrosolCharacter> OwnerCharacter;
};
