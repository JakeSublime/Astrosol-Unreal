#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMachine.generated.h"

class UAstrosolContainerComponent;
class UAstrosolInventoryComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class AAstrosolCharacter;

/**
 * One placed machine. Kind, power, fuel, and screen come from the item JSON.
 * Crafting and fuel advance on a short timer, not on the frame.
 */
UCLASS()
class ASTROSOL_API AAstrosolMachine : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolMachine();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void Setup(EAstrosolItemId ItemId);
	EAstrosolItemId GetItemId() const { return ItemId; }
	FName GetUiKey() const;
	FName GetKind() const { return Kind; }
	FName GetStation() const { return Station; }
	int32 GetTier() const { return Tier; }
	bool HasSuitPlug() const { return bSuitPlug; }
	bool IsSuitPowerOn() const { return bSuitPower; }
	void SetSuitPower(bool bOn);
	float GetPowerDraw() const { return PowerDraw; }
	float GetPowerMake() const { return PowerMake; }
	float GetBatteryCapacity() const { return BatteryCapacity; }
	float GetCharge() const { return Charge; }
	void SetCharge(float Value);
	bool IsCable() const { return Kind == FName(TEXT("cable")); }
	bool IsCrafter() const { return Kind == FName(TEXT("crafter")) || Kind == FName(TEXT("furnace")); }
	bool IsLight() const { return Kind == FName(TEXT("light")); }
	bool IsGenerator() const { return Kind == FName(TEXT("generator")); }
	bool IsSolar() const { return Kind == FName(TEXT("solar")); }
	bool IsBattery() const { return Kind == FName(TEXT("battery")); }
	bool IsOxygenator() const { return Kind == FName(TEXT("oxygenator")); }
	bool IsTank() const { return Kind == FName(TEXT("tank")); }
	bool IsThermal() const { return Kind == FName(TEXT("thermal")); }
	bool IsStorage() const { return Kind == FName(TEXT("storage")); }
	void RefreshTankLook();
	bool AcceptsContainerItem(EAstrosolItemId ItemId) const;
	UAstrosolContainerComponent* GetFuel() const { return Fuel; }

	void SetPowered(bool bOn);
	bool IsPowered() const { return bPowered; }
	void SetGridId(int32 Id) { GridId = Id; }
	int32 GetGridId() const { return GridId; }

	const TArray<FAstrosolCraftJob>& GetCraftQueue() const { return CraftQueue; }
	FString GetCraftStatus() const;
	float GetCraftProgress() const;
	bool QueueRecipe(UAstrosolInventoryComponent* Inventory, EAstrosolRecipeId RecipeId, int32 Count);
	bool CancelQueuedJob(int32 Index);
	int32 GetMaxCrafts(UAstrosolInventoryComponent* Inventory, EAstrosolRecipeId RecipeId) const;

	/** Burns one fuel cycle from the fuel slots when a cycle is not already running. */
	bool TryBurnFuel();
	float GetBurnLeft() const { return BurnLeft; }
	void RestoreSave(float InCharge, float InBurnLeft, const TArray<FAstrosolItemStack>& InFuel, const TArray<FName>& InRecipeKeys, const TArray<float>& InRemaining, const TArray<uint8>& InStarted);

private:
	void Step();
	void StepCraft(UAstrosolInventoryComponent* Inventory);
	UAstrosolInventoryComponent* FindInventory() const;
	AAstrosolCharacter* FindPlayer() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> TankFill;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> TankLabel;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Lamp;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UAstrosolContainerComponent> Fuel;

	EAstrosolItemId ItemId = EAstrosolItemId::None;
	FName Kind;
	FName Station;
	int32 Tier = 0;
	bool bSuitPlug = false;
	bool bSuitPower = false;
	float PowerDraw = 0.0f;
	float PowerMake = 0.0f;
	float BatteryCapacity = 0.0f;
	float Charge = 0.0f;
	float FuelSeconds = 0.0f;
	FName FuelA;
	FName FuelB;
	bool bPowered = false;
	int32 GridId = INDEX_NONE;
	float BurnLeft = 0.0f;

	UPROPERTY()
	TArray<FAstrosolCraftJob> CraftQueue;

	FTimerHandle StepTimer;
};
