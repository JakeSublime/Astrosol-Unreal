#include "AstrosolSave.h"

#include "Astrosol.h"
#include "AstrosolBuildCube.h"
#include "AstrosolCableRun.h"
#include "AstrosolCharacter.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolControls.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolDropPod.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemContainer.h"
#include "AstrosolItemTypes.h"
#include "AstrosolMachine.h"
#include "AstrosolMeteor.h"
#include "AstrosolMeteorField.h"
#include "AstrosolPickup.h"
#include "AstrosolRockField.h"
#include "AstrosolRoom.h"
#include "AstrosolSkyRig.h"
#include "AstrosolSurvivalComponent.h"
#include "AstrosolWorldLayout.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "TimerManager.h"
#include "VoxelData/VoxelSave.h"
#include "VoxelTools/VoxelDataTools.h"
#include "VoxelWorld.h"

namespace AstrosolSave
{
	constexpr uint32 Magic = 0x41535452; // ASTR
	// 2: meteors are saved as the puzzle pieces that were mined. Version 1 still loads, with whole meteors.
	constexpr int32 Version = 2;
	constexpr int32 OldestVersion = 1;

	FAstrosolItemStack StackFromKey(FName Key, int32 Count)
	{
		FAstrosolItemStack Stack;
		Stack.Key = Key;
		Stack.Id = AstrosolItems::ItemIdFromKey(Key);
		Stack.Count = Count;
		if (Stack.Id == EAstrosolItemId::None || Count <= 0)
		{
			return FAstrosolItemStack();
		}
		return Stack;
	}

	void WriteStack(FArchive& Ar, const FAstrosolItemStack& Stack)
	{
		FName Key = Stack.Key.IsNone() ? AstrosolItems::PieceKey(Stack.Id) : Stack.Key;
		int32 Count = Stack.IsEmpty() ? 0 : Stack.Count;
		Ar << Key;
		Ar << Count;
	}

	void ReadStack(FArchive& Ar, FAstrosolItemStack& Stack)
	{
		FName Key;
		int32 Count = 0;
		Ar << Key;
		Ar << Count;
		Stack = StackFromKey(Key, Count);
	}

	void WriteStacks(FArchive& Ar, const TArray<FAstrosolItemStack>& Slots)
	{
		int32 Num = Slots.Num();
		Ar << Num;
		for (const FAstrosolItemStack& Stack : Slots)
		{
			WriteStack(Ar, Stack);
		}
	}

	void ReadStacks(FArchive& Ar, TArray<FAstrosolItemStack>& Slots)
	{
		int32 Num = 0;
		Ar << Num;
		Num = FMath::Clamp(Num, 0, 256);
		Slots.SetNum(Num);
		for (FAstrosolItemStack& Stack : Slots)
		{
			ReadStack(Ar, Stack);
		}
	}

	void WriteQueue(FArchive& Ar, const TArray<FAstrosolCraftJob>& Queue)
	{
		int32 Num = Queue.Num();
		Ar << Num;
		for (const FAstrosolCraftJob& Job : Queue)
		{
			FName Key = NAME_None;
			if (const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId))
			{
				Key = Recipe->Key;
			}
			float Remaining = Job.RemainingSeconds;
			uint8 Started = Job.bStarted ? 1 : 0;
			Ar << Key;
			Ar << Remaining;
			Ar << Started;
		}
	}

	void ReadQueue(FArchive& Ar, TArray<FName>& Keys, TArray<float>& Remaining, TArray<uint8>& Started)
	{
		int32 Num = 0;
		Ar << Num;
		Num = FMath::Clamp(Num, 0, 32);
		Keys.SetNum(Num);
		Remaining.SetNum(Num);
		Started.SetNum(Num);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Ar << Keys[Index];
			Ar << Remaining[Index];
			Ar << Started[Index];
		}
	}

	AVoxelWorld* FindVoxelWorld(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			if (It->IsCreated())
			{
				return *It;
			}
		}
		return nullptr;
	}

	AAstrosolSkyRig* FindSky(UWorld* World)
	{
		if (!World)
		{
			return nullptr;
		}
		for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	void SerializeChunk(FArchive& Ar, FAstrosolMeteorChunkRecord& Chunk)
	{
		Ar << Chunk.Key;
		Ar << Chunk.Variant;
		Ar << Chunk.Scale;
		Ar << Chunk.Piece;
		Ar << Chunk.Half;
		Ar << Chunk.Transform;
	}

	FString PickupFolder(EAstrosolItemId ItemId)
	{
		if (const TCHAR* MeteorFolder = AstrosolMeteorKind::DropFolder(ItemId))
		{
			if (MeteorFolder[0] != 0)
			{
				return MeteorFolder;
			}
		}
		if (AstrosolItems::PieceKey(ItemId) == FName(TEXT("sphalerite")))
		{
			return TEXT("/Game/Astrosol/Items/Drops/Sphalerite/Meshes");
		}
		return FString();
	}
}

bool UAstrosolSaveSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UAstrosolSaveSubsystem::Deinitialize()
{
	StopAutosave();
	Super::Deinitialize();
}

UAstrosolSaveSubsystem* UAstrosolSaveSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UAstrosolSaveSubsystem>() : nullptr;
}

FString UAstrosolSaveSubsystem::SavePath()
{
	FString Folder = AstrosolGameConfig::GetString(TEXT("save_folder"), TEXT("temp/saves"));
	// An automated check never touches the player's own save.
	FString File = AstrosolControls::UiCaptureWanted()
		? FString(TEXT("check.sav"))
		: AstrosolGameConfig::GetString(TEXT("save_file"), TEXT("autosave.sav"));
	if (Folder.IsEmpty())
	{
		Folder = TEXT("temp/saves");
	}
	if (File.IsEmpty())
	{
		File = TEXT("autosave.sav");
	}
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / Folder / File);
}

bool UAstrosolSaveSubsystem::HasSaveFile()
{
	return FPaths::FileExists(SavePath());
}

void UAstrosolSaveSubsystem::StartAutosave()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		AstrosolLogFailure(TEXT("AstrosolSave autosave"), TEXT("UAstrosolSaveSubsystem::StartAutosave"), TEXT("The world is missing"));
		return;
	}
	const float Seconds = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("save_autosave_seconds"), 300.0f), 30.0f);
	World->GetTimerManager().SetTimer(AutosaveTimer, this, &UAstrosolSaveSubsystem::OnAutosaveTimer, Seconds, true);
}

void UAstrosolSaveSubsystem::StopAutosave()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutosaveTimer);
	}
}

void UAstrosolSaveSubsystem::OnAutosaveTimer()
{
	if (!SaveNow())
	{
		AstrosolLogFailure(TEXT("AstrosolSave autosave"), TEXT("UAstrosolSaveSubsystem::OnAutosaveTimer"), TEXT("The autosave did not write"));
	}
}

bool UAstrosolSaveSubsystem::SaveNow()
{
	if (bSaving)
	{
		return false;
	}
	UWorld* World = GetWorld();
	AAstrosolCharacter* Player = World ? Cast<AAstrosolCharacter>(World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr) : nullptr;
	AVoxelWorld* VoxelWorld = AstrosolSave::FindVoxelWorld(World);
	if (!World || !Player || !VoxelWorld)
	{
		AstrosolLogFailure(TEXT("AstrosolSave write"), TEXT("UAstrosolSaveSubsystem::SaveNow"), TEXT("The player or voxel world is not ready"));
		return false;
	}

	bSaving = true;
	FBufferArchive Archive(true);
	uint32 Magic = AstrosolSave::Magic;
	int32 Version = AstrosolSave::Version;
	Archive << Magic;
	Archive << Version;

	FVector Location = Player->GetActorLocation();
	FRotator Rotation = Player->GetActorRotation();
	FRotator Control = Player->GetControlRotation();
	Archive << Location;
	Archive << Rotation;
	Archive << Control;

	AAstrosolDropPod* Pod = Player->GetDropPod();
	uint8 bInPod = Player->IsInDropPod() ? 1 : 0;
	uint8 PodPhase = Pod ? Pod->GetPhaseId() : 0;
	uint8 bHatchGone = (Pod && Pod->HasLeftSeat()) || (Pod && PodPhase >= 6) ? 1 : 0;
	Archive << bInPod;
	Archive << PodPhase;
	Archive << bHatchGone;

	if (UAstrosolSurvivalComponent* Survival = Player->GetSurvival())
	{
		float Health = Survival->GetHealth();
		float Hunger = Survival->GetHunger();
		float Thirst = Survival->GetThirst();
		float Oxygen = Survival->GetOxygen();
		float SuitEnergy = Survival->GetSuitEnergy();
		float SuitIntegrity = Survival->GetSuitIntegrity();
		float Hydrogen = Survival->GetHydrogen();
		float CoreTemp = Survival->GetCoreTempC();
		float Radiation = Survival->GetRadiationDose();
		Archive << Health << Hunger << Thirst << Oxygen << SuitEnergy << SuitIntegrity << Hydrogen << CoreTemp << Radiation;
	}
	else
	{
		float Zero = 0.0f;
		for (int32 Index = 0; Index < 9; ++Index)
		{
			Archive << Zero;
		}
	}

	if (AAstrosolSkyRig* Sky = AstrosolSave::FindSky(World))
	{
		float Hours = Sky->GetClockHours();
		Archive << Hours;
	}
	else
	{
		float Hours = 6.0f;
		Archive << Hours;
	}

	UAstrosolInventoryComponent* Inventory = Player->GetInventory();
	TArray<FAstrosolItemStack> Backpack = Inventory ? Inventory->GetBackpack() : TArray<FAstrosolItemStack>();
	AstrosolSave::WriteStacks(Archive, Backpack);
	int32 HotbarNum = Inventory ? Inventory->GetHotbar().Num() : 0;
	Archive << HotbarNum;
	if (Inventory)
	{
		for (EAstrosolItemId Id : Inventory->GetHotbar())
		{
			FName Key = AstrosolItems::PieceKey(Id);
			Archive << Key;
		}
		FName Suit = AstrosolItems::PieceKey(Inventory->GetSuitSlot());
		FName Converter = AstrosolItems::PieceKey(Inventory->GetConverterSlot());
		Archive << Suit;
		Archive << Converter;
		int32 UpgradeNum = AstrosolItems::UpgradeSlots;
		Archive << UpgradeNum;
		for (int32 Index = 0; Index < UpgradeNum; ++Index)
		{
			FName Key = AstrosolItems::PieceKey(Inventory->GetUpgradeSlot(Index));
			Archive << Key;
		}
		AstrosolSave::WriteQueue(Archive, Inventory->GetSuitCraftQueue());
		int32 Selected = Inventory->GetSelectedHotbar();
		Archive << Selected;
	}

	TArray<FAstrosolItemStack> LockerSlots;
	if (Pod && Pod->GetLocker())
	{
		LockerSlots = Pod->GetLocker()->GetSlots();
	}
	AstrosolSave::WriteStacks(Archive, LockerSlots);

	FVoxelCompressedWorldSave VoxelSave;
	UVoxelDataTools::GetCompressedSave(VoxelWorld, VoxelSave);
	FBufferArchive VoxelArchive(true);
	VoxelSave.Serialize(VoxelArchive);
	int32 VoxelBytes = VoxelArchive.Num();
	Archive << VoxelBytes;
	Archive.Serialize(VoxelArchive.GetData(), VoxelBytes);

	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = FAstrosolWorldLayout::Find(VoxelWorld);
	int32 LayerCount = Layout.IsValid() ? Layout->GetLayerCount() : 0;
	Archive << LayerCount;
	for (int32 Layer = 0; Layer < LayerCount; ++Layer)
	{
		FName LayerName = NAME_None;
		if (const IAstrosolWorldFeatureLayer* FeatureLayer = Layout->GetLayer(Layer))
		{
			LayerName = FeatureLayer->GetName();
		}
		TArray<uint64> Removed;
		Layout->CopyRemoved(Layer, Removed);
		int32 RemovedNum = Removed.Num();
		Archive << LayerName;
		Archive << RemovedNum;
		for (uint64 Key : Removed)
		{
			Archive << Key;
		}
	}

	TArray<uint64> DropKeys;
	TArray<int32> DropShapes;
	TArray<float> DropScales;
	TArray<FTransform> DropTransforms;
	TArray<uint64> BrokenDrops;
	if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
	{
		Rocks->CopyBrokenDropKeys(BrokenDrops);
		Rocks->CopyDroppedRocks(DropKeys, DropShapes, DropScales, DropTransforms);
	}
	int32 BrokenDropNum = BrokenDrops.Num();
	Archive << BrokenDropNum;
	for (uint64 Key : BrokenDrops)
	{
		Archive << Key;
	}
	int32 DropNum = DropKeys.Num();
	Archive << DropNum;
	for (int32 Index = 0; Index < DropNum; ++Index)
	{
		Archive << DropKeys[Index];
		Archive << DropShapes[Index];
		Archive << DropScales[Index];
		Archive << DropTransforms[Index];
	}

	TArray<AAstrosolMachine*> Machines;
	for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
	{
		Machines.Add(*It);
	}
	int32 MachineNum = Machines.Num();
	Archive << MachineNum;
	for (AAstrosolMachine* Machine : Machines)
	{
		FName Key = AstrosolItems::PieceKey(Machine->GetItemId());
		FTransform Transform = Machine->GetActorTransform();
		float Charge = Machine->GetCharge();
		float Burn = Machine->GetBurnLeft();
		Archive << Key;
		Archive << Transform;
		Archive << Charge;
		Archive << Burn;
		TArray<FAstrosolItemStack> Fuel = Machine->GetFuel() ? Machine->GetFuel()->GetSlots() : TArray<FAstrosolItemStack>();
		AstrosolSave::WriteStacks(Archive, Fuel);
		AstrosolSave::WriteQueue(Archive, Machine->GetCraftQueue());
	}

	TArray<AAstrosolBuildCube*> Cubes;
	for (TActorIterator<AAstrosolBuildCube> It(World); It; ++It)
	{
		Cubes.Add(*It);
	}
	int32 CubeNum = Cubes.Num();
	Archive << CubeNum;
	for (AAstrosolBuildCube* Cube : Cubes)
	{
		FName Key = AstrosolItems::PieceKey(Cube->GetItemId());
		FIntVector Cell = Cube->GetCell();
		uint8 Open = Cube->IsOpen() ? 1 : 0;
		Archive << Key;
		Archive << Cell;
		Archive << Open;
	}

	TArray<AAstrosolCableRun*> Cables;
	for (TActorIterator<AAstrosolCableRun> It(World); It; ++It)
	{
		if (!It->IsPreview())
		{
			Cables.Add(*It);
		}
	}
	int32 CableNum = Cables.Num();
	Archive << CableNum;
	for (AAstrosolCableRun* Cable : Cables)
	{
		FVector Start = Cable->GetStart();
		FVector End = Cable->GetEnd();
		Archive << Start;
		Archive << End;
	}

	TArray<AAstrosolPickup*> Pickups;
	for (TActorIterator<AAstrosolPickup> It(World); It; ++It)
	{
		Pickups.Add(*It);
	}
	int32 PickupNum = Pickups.Num();
	Archive << PickupNum;
	for (AAstrosolPickup* Pickup : Pickups)
	{
		FName Key = AstrosolItems::PieceKey(Pickup->GetItemId());
		FTransform Transform = Pickup->GetActorTransform();
		Archive << Key;
		Archive << Transform;
	}

	TArray<FAstrosolMinedMeteor> Mined;
	TArray<FAstrosolMeteorChunkRecord> MeteorChunks;
	if (const UAstrosolMeteorField* MeteorField = UAstrosolMeteorField::Get(this))
	{
		MeteorField->CopyForSave(Mined, MeteorChunks);
	}
	int32 MinedNum = Mined.Num();
	Archive << MinedNum;
	for (FAstrosolMinedMeteor& Meteor : Mined)
	{
		Archive << Meteor.Key;
		Archive << Meteor.Removed;
	}
	int32 ChunkNum = MeteorChunks.Num();
	Archive << ChunkNum;
	for (FAstrosolMeteorChunkRecord& Chunk : MeteorChunks)
	{
		AstrosolSave::SerializeChunk(Archive, Chunk);
	}

	const FString Path = SavePath();
	const FString TempPath = Path + TEXT(".tmp");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const bool bWrote = FFileHelper::SaveArrayToFile(Archive, *TempPath);
	bool bOk = false;
	if (bWrote)
	{
		IFileManager::Get().Delete(*Path, false, true);
		bOk = IFileManager::Get().Move(*Path, *TempPath);
	}
	if (!bOk)
	{
		AstrosolLogFailure(TEXT("AstrosolSave write"), TEXT("UAstrosolSaveSubsystem::SaveNow"), FString::Printf(TEXT("Could not write %s"), *Path));
	}
	bSaving = false;
	return bOk;
}

bool UAstrosolSaveSubsystem::LoadNow()
{
	UWorld* World = GetWorld();
	AAstrosolCharacter* Player = World ? Cast<AAstrosolCharacter>(World->GetFirstPlayerController() ? World->GetFirstPlayerController()->GetPawn() : nullptr) : nullptr;
	AVoxelWorld* VoxelWorld = AstrosolSave::FindVoxelWorld(World);
	const FString Path = SavePath();
	TArray<uint8> Bytes;
	if (!World || !Player || !VoxelWorld || !FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		AstrosolLogFailure(TEXT("AstrosolSave load"), TEXT("UAstrosolSaveSubsystem::LoadNow"), FString::Printf(TEXT("Could not read %s"), *Path));
		return false;
	}

	FMemoryReader Archive(Bytes, true);
	uint32 Magic = 0;
	int32 Version = 0;
	Archive << Magic;
	Archive << Version;
	if (Magic != AstrosolSave::Magic || Version < AstrosolSave::OldestVersion || Version > AstrosolSave::Version)
	{
		AstrosolLogFailure(TEXT("AstrosolSave load"), TEXT("UAstrosolSaveSubsystem::LoadNow"), TEXT("The save file is not a current Astrosol save"));
		return false;
	}

	FVector Location;
	FRotator Rotation;
	FRotator Control;
	Archive << Location;
	Archive << Rotation;
	Archive << Control;

	uint8 bInPod = 0;
	uint8 PodPhase = 0;
	uint8 bHatchGone = 0;
	Archive << bInPod;
	Archive << PodPhase;
	Archive << bHatchGone;

	float Health = 100, Hunger = 80, Thirst = 70, Oxygen = 100, SuitEnergy = 100, SuitIntegrity = 50, Hydrogen = 100, CoreTemp = 37, Radiation = 0;
	Archive << Health << Hunger << Thirst << Oxygen << SuitEnergy << SuitIntegrity << Hydrogen << CoreTemp << Radiation;

	float Hours = 6.0f;
	Archive << Hours;

	TArray<FAstrosolItemStack> Backpack;
	AstrosolSave::ReadStacks(Archive, Backpack);
	int32 HotbarNum = 0;
	Archive << HotbarNum;
	TArray<FName> Hotbar;
	Hotbar.SetNum(FMath::Clamp(HotbarNum, 0, 32));
	for (FName& Key : Hotbar)
	{
		Archive << Key;
	}
	FName Suit = NAME_None;
	FName Converter = NAME_None;
	Archive << Suit;
	Archive << Converter;
	int32 UpgradeNum = 0;
	Archive << UpgradeNum;
	TArray<FName> Upgrades;
	Upgrades.SetNum(FMath::Clamp(UpgradeNum, 0, 16));
	for (FName& Key : Upgrades)
	{
		Archive << Key;
	}
	TArray<FName> RecipeKeys;
	TArray<float> Remaining;
	TArray<uint8> Started;
	AstrosolSave::ReadQueue(Archive, RecipeKeys, Remaining, Started);
	int32 Selected = 0;
	Archive << Selected;

	TArray<FAstrosolItemStack> LockerSlots;
	AstrosolSave::ReadStacks(Archive, LockerSlots);

	int32 VoxelBytes = 0;
	Archive << VoxelBytes;
	if (VoxelBytes < 0 || VoxelBytes > Bytes.Num())
	{
		AstrosolLogFailure(TEXT("AstrosolSave load"), TEXT("UAstrosolSaveSubsystem::LoadNow"), TEXT("The terrain save block is the wrong size"));
		return false;
	}
	TArray<uint8> VoxelData;
	VoxelData.SetNumUninitialized(VoxelBytes);
	Archive.Serialize(VoxelData.GetData(), VoxelBytes);
	FMemoryReader VoxelReader(VoxelData, true);
	FVoxelCompressedWorldSave VoxelSave;
	VoxelSave.Serialize(VoxelReader);
	if (!UVoxelDataTools::LoadFromCompressedSave(VoxelWorld, VoxelSave))
	{
		AstrosolLogFailure(TEXT("AstrosolSave load"), TEXT("UAstrosolSaveSubsystem::LoadNow"), TEXT("The voxel world refused the terrain save"));
		return false;
	}

	TSharedPtr<FAstrosolWorldLayout, ESPMode::ThreadSafe> Layout = FAstrosolWorldLayout::Find(VoxelWorld);
	int32 LayerCount = 0;
	Archive << LayerCount;
	LayerCount = FMath::Clamp(LayerCount, 0, 64);
	for (int32 LayerIndex = 0; LayerIndex < LayerCount; ++LayerIndex)
	{
		FName LayerName;
		int32 RemovedNum = 0;
		Archive << LayerName;
		Archive << RemovedNum;
		RemovedNum = FMath::Clamp(RemovedNum, 0, 100000);
		const int32 Layer = Layout.IsValid() ? Layout->FindLayer(LayerName) : INDEX_NONE;
		for (int32 Index = 0; Index < RemovedNum; ++Index)
		{
			uint64 Key = 0;
			Archive << Key;
			if (Layout.IsValid() && Layer != INDEX_NONE)
			{
				Layout->MarkRemoved(Layer, Key);
			}
		}
	}

	TArray<uint64> BrokenDrops;
	int32 BrokenDropNum = 0;
	Archive << BrokenDropNum;
	BrokenDropNum = FMath::Clamp(BrokenDropNum, 0, 100000);
	BrokenDrops.SetNum(BrokenDropNum);
	for (uint64& Key : BrokenDrops)
	{
		Archive << Key;
	}
	int32 DropNum = 0;
	Archive << DropNum;
	DropNum = FMath::Clamp(DropNum, 0, 100000);
	TArray<uint64> DropKeys;
	TArray<int32> DropShapes;
	TArray<float> DropScales;
	TArray<FTransform> DropTransforms;
	DropKeys.SetNum(DropNum);
	DropShapes.SetNum(DropNum);
	DropScales.SetNum(DropNum);
	DropTransforms.SetNum(DropNum);
	for (int32 Index = 0; Index < DropNum; ++Index)
	{
		Archive << DropKeys[Index];
		Archive << DropShapes[Index];
		Archive << DropScales[Index];
		Archive << DropTransforms[Index];
	}
	if (UAstrosolRockField* Rocks = UAstrosolRockField::Get(this))
	{
		Rocks->RestoreBrokenDropKeys(BrokenDrops);
		Rocks->ApplySavedRemovals();
		Rocks->RestoreDroppedRocks(DropKeys, DropShapes, DropScales, DropTransforms);
	}

	for (TActorIterator<AAstrosolMachine> It(World); It; ++It)
	{
		It->Destroy();
	}
	int32 MachineNum = 0;
	Archive << MachineNum;
	MachineNum = FMath::Clamp(MachineNum, 0, 4096);
	for (int32 Index = 0; Index < MachineNum; ++Index)
	{
		FName Key;
		FTransform Transform;
		float Charge = 0.0f;
		float Burn = 0.0f;
		Archive << Key;
		Archive << Transform;
		Archive << Charge;
		Archive << Burn;
		TArray<FAstrosolItemStack> Fuel;
		AstrosolSave::ReadStacks(Archive, Fuel);
		TArray<FName> MachineRecipes;
		TArray<float> MachineRemaining;
		TArray<uint8> MachineStarted;
		AstrosolSave::ReadQueue(Archive, MachineRecipes, MachineRemaining, MachineStarted);
		const EAstrosolItemId Id = AstrosolItems::ItemIdFromKey(Key);
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AAstrosolMachine* Machine = World->SpawnActor<AAstrosolMachine>(Transform.GetLocation(), Transform.Rotator(), Spawn);
		if (!Machine || Id == EAstrosolItemId::None)
		{
			AstrosolLogFailure(TEXT("AstrosolSave machine"), TEXT("UAstrosolSaveSubsystem::LoadNow"), FString::Printf(TEXT("Could not restore machine %s"), *Key.ToString()));
			continue;
		}
		Machine->Setup(Id);
		Machine->RestoreSave(Charge, Burn, Fuel, MachineRecipes, MachineRemaining, MachineStarted);
	}

	for (TActorIterator<AAstrosolBuildCube> It(World); It; ++It)
	{
		It->Destroy();
	}
	int32 CubeNum = 0;
	Archive << CubeNum;
	CubeNum = FMath::Clamp(CubeNum, 0, 20000);
	for (int32 Index = 0; Index < CubeNum; ++Index)
	{
		FName Key;
		FIntVector Cell;
		uint8 Open = 0;
		Archive << Key;
		Archive << Cell;
		Archive << Open;
		const EAstrosolItemId Id = AstrosolItems::ItemIdFromKey(Key);
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AAstrosolBuildCube* Cube = World->SpawnActor<AAstrosolBuildCube>(AAstrosolBuildCube::WorldFromCell(Cell), FRotator::ZeroRotator, Spawn);
		if (!Cube || Id == EAstrosolItemId::None)
		{
			AstrosolLogFailure(TEXT("AstrosolSave cube"), TEXT("UAstrosolSaveSubsystem::LoadNow"), FString::Printf(TEXT("Could not restore building piece %s"), *Key.ToString()));
			continue;
		}
		Cube->Setup(Id);
		Cube->SetCell(Cell);
		Cube->RestoreOpen(Open != 0);
	}

	for (TActorIterator<AAstrosolCableRun> It(World); It; ++It)
	{
		if (!It->IsPreview())
		{
			It->Destroy();
		}
	}
	int32 CableNum = 0;
	Archive << CableNum;
	CableNum = FMath::Clamp(CableNum, 0, 20000);
	for (int32 Index = 0; Index < CableNum; ++Index)
	{
		FVector Start, End;
		Archive << Start;
		Archive << End;
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AAstrosolCableRun* Cable = World->SpawnActor<AAstrosolCableRun>(Start, FRotator::ZeroRotator, Spawn))
		{
			Cable->Setup(Start, End);
		}
	}

	for (TActorIterator<AAstrosolPickup> It(World); It; ++It)
	{
		It->Destroy();
	}
	int32 PickupNum = 0;
	Archive << PickupNum;
	PickupNum = FMath::Clamp(PickupNum, 0, 20000);
	for (int32 Index = 0; Index < PickupNum; ++Index)
	{
		FName Key;
		FTransform Transform;
		Archive << Key;
		Archive << Transform;
		const EAstrosolItemId Id = AstrosolItems::ItemIdFromKey(Key);
		const FString Folder = AstrosolSave::PickupFolder(Id);
		if (Id == EAstrosolItemId::None || Folder.IsEmpty())
		{
			AstrosolLogFailure(TEXT("AstrosolSave pickup"), TEXT("UAstrosolSaveSubsystem::LoadNow"), FString::Printf(TEXT("Could not restore pickup %s"), *Key.ToString()));
			continue;
		}
		if (AAstrosolPickup* Pickup = AAstrosolPickup::SpawnAt(World, Transform.GetLocation(), Id, Folder, Index))
		{
			Pickup->SetActorTransform(Transform);
		}
	}

	// The meteor block is the last one in the file. An older save held cut meshes there, which
	// no longer fit, so those meteors come back whole.
	TArray<FAstrosolMinedMeteor> Mined;
	TArray<FAstrosolMeteorChunkRecord> MeteorChunks;
	if (Version >= 2)
	{
		int32 MinedNum = 0;
		Archive << MinedNum;
		for (int32 Index = 0; Index < MinedNum && !Archive.IsError(); ++Index)
		{
			FAstrosolMinedMeteor& Meteor = Mined.AddDefaulted_GetRef();
			Archive << Meteor.Key;
			Archive << Meteor.Removed;
		}
		int32 ChunkNum = 0;
		Archive << ChunkNum;
		for (int32 Index = 0; Index < ChunkNum && !Archive.IsError(); ++Index)
		{
			AstrosolSave::SerializeChunk(Archive, MeteorChunks.AddDefaulted_GetRef());
		}
		if (Archive.IsError())
		{
			AstrosolLogFailure(TEXT("AstrosolSave meteors"), TEXT("UAstrosolSaveSubsystem::LoadNow"), TEXT("The meteor part of the save is damaged, so meteors come back whole"));
			Mined.Reset();
			MeteorChunks.Reset();
		}
	}
	if (UAstrosolMeteorField* MeteorField = UAstrosolMeteorField::Get(this))
	{
		MeteorField->RestoreFromSave(Mined, MeteorChunks);
	}

	if (UAstrosolInventoryComponent* Inventory = Player->GetInventory())
	{
		Inventory->RestoreSave(Backpack, Hotbar, Suit, Converter, Upgrades, RecipeKeys, Remaining, Started, Selected);
	}
	if (AAstrosolDropPod* Pod = Player->GetDropPod())
	{
		if (UAstrosolContainerComponent* Locker = Pod->GetLocker())
		{
			Locker->EditSlots() = LockerSlots;
		}
		Pod->RestoreLoadedRide(bInPod == 0, bHatchGone != 0);
	}
	if (UAstrosolSurvivalComponent* Survival = Player->GetSurvival())
	{
		Survival->RestoreSave(Health, Hunger, Thirst, Oxygen, SuitEnergy, SuitIntegrity, Hydrogen, CoreTemp, Radiation);
	}
	if (AAstrosolSkyRig* Sky = AstrosolSave::FindSky(World))
	{
		Sky->SetClockHours(Hours);
	}

	if (bInPod == 0)
	{
		Player->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* Controller = Player->GetController())
		{
			Controller->SetControlRotation(Control);
		}
		Player->RestoreLoadedOnFoot();
	}

	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->NotifyChanged();
	}
	return true;
}
