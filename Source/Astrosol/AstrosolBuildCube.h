#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AstrosolItemTypes.h"
#include "AstrosolBuildCube.generated.h"

class UStaticMeshComponent;

/**
 * One placed building piece. Cubes, doors, ladders, and gas lines snap to a 1 m grid.
 * A closed door seals. An open door does not. A ladder is climbed by walking into it.
 */
UCLASS()
class ASTROSOL_API AAstrosolBuildCube : public AActor
{
	GENERATED_BODY()

public:
	AAstrosolBuildCube();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void Setup(EAstrosolItemId ItemId);
	EAstrosolItemId GetItemId() const { return ItemId; }
	FIntVector GetCell() const { return Cell; }
	void SetCell(FIntVector InCell) { Cell = InCell; }
	bool IsDoor() const { return bDoor; }
	bool IsLadder() const { return bLadder; }
	bool IsPipe() const { return bPipe; }
	bool IsOpen() const { return bOpen; }
	bool IsAirtight() const { return bAirtight && !(bDoor && bOpen) && !bLadder && !bPipe; }
	bool BlocksRoom() const { return !bLadder && !bPipe && !(bDoor && bOpen); }
	float GetHeatLeak() const { return HeatLeak; }
	void ToggleDoor(const FVector& PlayerCm);
	void RestoreOpen(bool bInOpen);
	void RefreshPipeMesh();

	static FIntVector CellFromWorld(const FVector& WorldCm);
	static FVector WorldFromCell(FIntVector Cell);
	static FVector FloorFromCell(FIntVector Cell);
	static void RefreshPipesAround(UWorld* World, FIntVector Cell);

private:
	void ApplyDoorPose();
	void ApplyLadderOrPipeMesh();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Leaf;

	EAstrosolItemId ItemId = EAstrosolItemId::None;
	FIntVector Cell = FIntVector::ZeroValue;
	bool bDoor = false;
	bool bLadder = false;
	bool bPipe = false;
	bool bOpen = false;
	bool bAirtight = true;
	bool bHingeRight = false;
	float OpenYaw = -90.0f;
	float HeatLeak = 1.0f;
};
