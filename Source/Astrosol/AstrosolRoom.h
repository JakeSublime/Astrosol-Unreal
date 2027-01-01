#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolRoom.generated.h"

class AAstrosolBuildCube;
class AAstrosolCharacter;
class AAstrosolMachine;
class AVoxelWorld;

UENUM()
enum class EAstrosolRoomState : uint8
{
	Searching,
	Enclosed,
	Open
};

/** One remembered sealed or open space, owned by an oxygenator search. */
struct FAstrosolRoom
{
	int32 Id = INDEX_NONE;
	EAstrosolRoomState State = EAstrosolRoomState::Searching;
	FString Reason;
	TSet<FIntVector> Cells;
	int32 CellCount = 0;
	float VolumeM3 = 0.0f;
	float SurfaceM2 = 0.0f;
	float LeakSum = 0.0f;
	float OxygenM3 = 0.0f;
	float OxygenBankM3 = 0.0f;
	float TempC = -50.0f;
	float RestC = -50.0f;
	float DepthM = 0.0f;
	TWeakObjectPtr<AAstrosolMachine> Owner;
};

/**
 * Sealed rooms, brick cubes, oxygen, and room heat.
 * Search and atmosphere run on a 0.25 s timer, not on the frame.
 */
UCLASS()
class ASTROSOL_API UAstrosolRoomSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void RegisterCube(AAstrosolBuildCube* Cube);
	void UnregisterCube(AAstrosolBuildCube* Cube);
	AAstrosolBuildCube* FindCube(FIntVector Cell) const;
	AAstrosolBuildCube* FindCubeAtWorld(const FVector& WorldCm) const;
	bool CellTaken(FIntVector Cell) const;

	void NotifyChanged();
	void NotifyMachine(AAstrosolMachine* Machine);

	const FAstrosolRoom* FindRoomForMachine(const AAstrosolMachine* Machine) const;
	const FAstrosolRoom* FindRoomAtWorld(const FVector& WorldCm) const;
	bool PlayerBreathesRoomAir(const AAstrosolCharacter* Player) const;
	float PlayerRoomOxygenM3PerSecond(const AAstrosolCharacter* Player) const;

	FString StatusText(const AAstrosolMachine* Machine) const;
	FString ReasonText(const AAstrosolMachine* Machine) const;

	static UAstrosolRoomSubsystem* Get(const UObject* WorldContext);

private:
	struct FSearch
	{
		TWeakObjectPtr<AAstrosolMachine> Oxygenator;
		TArray<FIntVector> Queue;
		TSet<FIntVector> Seen;
		TSet<FIntVector> Cells;
		float SurfaceM2 = 0.0f;
		float LeakSum = 0.0f;
		float DepthSum = 0.0f;
		FString FailReason;
		bool bFailed = false;
		FIntVector Origin = FIntVector::ZeroValue;
	};

	void Step();
	void RebuildSearches();
	void StepSearch(FSearch& Search, int32 Budget);
	void FinishSearch(FSearch& Search);
	void StepAtmosphere(float Dt);
	void SampleCell(const FIntVector& Cell, bool& bSolid, bool& bAirtight, float& HeatLeak, FName& Key) const;
	bool CellOpenToSky(const FIntVector& Cell) const;
	float SurfaceHeightM(const FIntVector& Cell) const;
	float UndergroundTempC(float DepthM) const;
	float SurfaceRestC() const;
	AVoxelWorld* FindVoxelWorld() const;
	AAstrosolCharacter* FindPlayer() const;
	bool TakeOxygenItem(AAstrosolMachine* Oxygenator);
	FIntVector VoxelOfWorld(const FVector& WorldCm) const;
	FVector WorldOfVoxel(const FIntVector& Voxel) const;

	TArray<TWeakObjectPtr<AAstrosolBuildCube>> Cubes;
	TMap<FIntVector, TWeakObjectPtr<AAstrosolBuildCube>> CubeByCell;
	TArray<FAstrosolRoom> Rooms;
	TArray<FSearch> Searches;
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	FTimerHandle StepTimer;
	bool bDirty = true;
	int32 NextRoomId = 1;
};
