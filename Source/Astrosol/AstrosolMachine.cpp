#include "AstrosolMachine.h"

#include "Astrosol.h"
#include "AstrosolCharacter.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolCraftRecipes.h"
#include "AstrosolGameConfig.h"
#include "AstrosolInventoryComponent.h"
#include "AstrosolItemContainer.h"
#include "AstrosolBuildCube.h"
#include "AstrosolItemDefinition.h"
#include "AstrosolPowerGrid.h"
#include "AstrosolRoom.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

namespace AstrosolMachine
{
	constexpr float StepSeconds = 0.25f;
}

AAstrosolMachine::AAstrosolMachine()
{
	PrimaryActorTick.bCanEverTick = false;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (Cube.Succeeded())
	{
		Mesh->SetStaticMesh(Cube.Object);
	}

	Lamp = CreateDefaultSubobject<UPointLightComponent>(TEXT("Lamp"));
	Lamp->SetupAttachment(Mesh);
	Lamp->SetIntensity(0.0f);
	Lamp->SetVisibility(false);

	TankFill = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TankFill"));
	TankFill->SetupAttachment(Mesh);
	TankFill->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TankFill->SetVisibility(false);

	TankLabel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TankLabel"));
	TankLabel->SetupAttachment(Mesh);
	TankLabel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TankLabel->SetVisibility(false);

	Fuel = CreateDefaultSubobject<UAstrosolContainerComponent>(TEXT("Fuel"));
}

void AAstrosolMachine::BeginPlay()
{
	Super::BeginPlay();
	if (UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(this))
	{
		Grid->Register(this);
	}
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->NotifyMachine(this);
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(StepTimer, this, &AAstrosolMachine::Step, AstrosolMachine::StepSeconds, true);
	}
}

void AAstrosolMachine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StepTimer);
	}
	if (UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(this))
	{
		Grid->Unregister(this);
	}
	if (UAstrosolRoomSubsystem* Rooms = UAstrosolRoomSubsystem::Get(this))
	{
		Rooms->NotifyMachine(this);
	}
	if (IsTank() || IsOxygenator())
	{
		AAstrosolBuildCube::RefreshPipesAround(GetWorld(), AAstrosolBuildCube::CellFromWorld(GetActorLocation()));
	}
	Super::EndPlay(EndPlayReason);
}

void AAstrosolMachine::Setup(EAstrosolItemId InItemId)
{
	ItemId = InItemId;
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	const UAstrosolItemDefinition* Item = Content ? Content->FindItem(AstrosolItems::PieceKey(InItemId)) : nullptr;
	if (!Item || !Item->IsMachine())
	{
		AstrosolLogFailure(
			TEXT("AstrosolMachine setup"),
			TEXT("AAstrosolMachine::Setup"),
			TEXT("Placed item is missing a machine block"));
		return;
	}

	Kind = Item->MachineKind;
	Station = Item->MachineStation.IsNone() ? Kind : Item->MachineStation;
	Tier = Item->MachineTier;
	bSuitPlug = Item->bSuitPlug;
	PowerDraw = Item->PowerDraw;
	PowerMake = Item->PowerMake;
	BatteryCapacity = Item->BatteryCapacity;
	FuelSeconds = Item->FuelSeconds;
	FuelA = Item->FuelA;
	FuelB = Item->FuelB;
	Charge = 0.0f;

	bool bUsedArt = false;
	if (!Item->MachineMesh.IsEmpty())
	{
		FString MeshPath = Item->MachineMesh;
		if (!MeshPath.Contains(TEXT(".")))
		{
			MeshPath += TEXT(".") + FPaths::GetBaseFilename(MeshPath);
		}
		if (UStaticMesh* Art = LoadObject<UStaticMesh>(nullptr, *MeshPath))
		{
			Mesh->SetStaticMesh(Art);
			Mesh->SetWorldScale3D(FVector::OneVector);
			Mesh->EmptyOverrideMaterials();
			bUsedArt = true;
		}
		else
		{
			AstrosolLogFailure(
				TEXT("AstrosolMachine mesh"),
				TEXT("AAstrosolMachine::Setup"),
				FString::Printf(TEXT("Could not load machine mesh %s"), *Item->MachineMesh));
		}
	}
	if (!bUsedArt)
	{
		const FVector Scale = Item->MachineSizeCm / 100.0f;
		Mesh->SetWorldScale3D(Scale);
		if (UMaterialInterface* Base = Mesh->GetMaterial(0))
		{
			if (UMaterialInstanceDynamic* Dyn = Mesh->CreateDynamicMaterialInstance(0, Base))
			{
				Dyn->SetVectorParameterValue(TEXT("Color"), Item->MachineColor);
			}
		}
	}

	if (Item->FuelSlots > 0 && Fuel)
	{
		Fuel->Setup(Item->Name, Item->FuelSlots, Item->PieceKey);
		if (IsTank() || IsOxygenator())
		{
			Fuel->SetAcceptCheck([this](EAstrosolItemId Id) { return AcceptsContainerItem(Id); });
		}
		if (IsTank())
		{
			if (UStaticMesh* Fill = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankFill.SM_GasTankFill")))
			{
				TankFill->SetStaticMesh(Fill);
				TankFill->SetVisibility(true);
			}
			RefreshTankLook();
		}
	}

	if (IsLight() && Lamp)
	{
		Lamp->SetLightColor(Item->MachineColor);
		Lamp->SetAttenuationRadius(AstrosolGameConfig::GetFloat(TEXT("light_radius_m"), 12.0f) * 100.0f);
	}
}

FName AAstrosolMachine::GetUiKey() const
{
	return AstrosolItems::PieceKey(ItemId);
}

void AAstrosolMachine::SetCharge(float Value)
{
	Charge = FMath::Clamp(Value, 0.0f, BatteryCapacity);
}

void AAstrosolMachine::SetSuitPower(bool bOn)
{
	bSuitPower = bOn && bSuitPlug;
}

void AAstrosolMachine::SetPowered(bool bOn)
{
	bPowered = bOn;
	if (Lamp)
	{
		const bool bLit = bOn && (IsLight() || IsCrafter());
		Lamp->SetVisibility(bLit);
		const float Intensity = IsLight()
			? AstrosolGameConfig::GetFloat(TEXT("light_intensity"), 4000.0f)
			: AstrosolGameConfig::GetFloat(TEXT("machine_glow_intensity"), 800.0f);
		Lamp->SetIntensity(bLit ? Intensity : 0.0f);
	}
}

AAstrosolCharacter* AAstrosolMachine::FindPlayer() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AAstrosolCharacter> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

UAstrosolInventoryComponent* AAstrosolMachine::FindInventory() const
{
	AAstrosolCharacter* Player = FindPlayer();
	return Player ? Player->GetInventory() : nullptr;
}

bool AAstrosolMachine::AcceptsContainerItem(EAstrosolItemId InItemId) const
{
	if (IsOxygenator())
	{
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		return Content && Content->KeyForItemId(InItemId) == FName(TEXT("oxygen"));
	}
	if (!IsTank())
	{
		return true;
	}
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	const FName Key = Content ? Content->KeyForItemId(InItemId) : NAME_None;
	if (Key != FName(TEXT("oxygen")) && Key != FName(TEXT("hydrogen")) && Key != FName(TEXT("nitrogen")))
	{
		return false;
	}
	if (!Fuel)
	{
		return true;
	}
	for (const FAstrosolItemStack& Stack : Fuel->GetSlots())
	{
		if (!Stack.IsEmpty() && Stack.Id != InItemId)
		{
			return false;
		}
	}
	return true;
}

void AAstrosolMachine::RefreshTankLook()
{
	if (!IsTank() || !Fuel)
	{
		return;
	}
	int32 Count = 0;
	FName Gas = NAME_None;
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	for (const FAstrosolItemStack& Stack : Fuel->GetSlots())
	{
		if (!Stack.IsEmpty())
		{
			Count += Stack.Count;
			if (Gas.IsNone() && Content)
			{
				Gas = Content->KeyForItemId(Stack.Id);
			}
		}
	}
	const int32 Slots = FMath::Max(Fuel->GetSlots().Num(), 1);
	const float Fill = FMath::Clamp(static_cast<float>(Count) / static_cast<float>(Slots), 0.0f, 1.0f);
	if (TankFill)
	{
		TankFill->SetRelativeScale3D(FVector(1.0f, 1.0f, Fill));
		TankFill->SetVisibility(Fill > 0.0f);
	}
	const TCHAR* LabelPath = TEXT("/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankLabelBlank.SM_GasTankLabelBlank");
	if (Gas == FName(TEXT("oxygen")))
	{
		LabelPath = TEXT("/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankLabelO2.SM_GasTankLabelO2");
	}
	else if (Gas == FName(TEXT("hydrogen")))
	{
		LabelPath = TEXT("/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankLabelH2.SM_GasTankLabelH2");
	}
	else if (Gas == FName(TEXT("nitrogen")))
	{
		LabelPath = TEXT("/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankLabelN2.SM_GasTankLabelN2");
	}
	if (TankLabel)
	{
		if (UStaticMesh* Label = LoadObject<UStaticMesh>(nullptr, LabelPath))
		{
			TankLabel->SetStaticMesh(Label);
			TankLabel->SetVisibility(true);
		}
	}
}

void AAstrosolMachine::Step()
{
	if (IsTank())
	{
		RefreshTankLook();
	}
	if (BurnLeft > 0.0f)
	{
		BurnLeft = FMath::Max(0.0f, BurnLeft - AstrosolMachine::StepSeconds);
	}
	if (IsCrafter())
	{
		StepCraft(FindInventory());
	}
}

bool AAstrosolMachine::TryBurnFuel()
{
	if (BurnLeft > 0.0f)
	{
		return true;
	}
	if (!Fuel || FuelA.IsNone() || FuelB.IsNone())
	{
		return false;
	}
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	if (!Content)
	{
		return false;
	}
	const EAstrosolItemId A = Content->ItemIdForKey(FuelA);
	const EAstrosolItemId B = Content->ItemIdForKey(FuelB);
	TArray<FAstrosolItemStack>& Slots = Fuel->EditSlots();
	int32 HaveA = 0;
	int32 HaveB = 0;
	for (const FAstrosolItemStack& Stack : Slots)
	{
		if (Stack.Id == A)
		{
			HaveA += Stack.Count;
		}
		if (Stack.Id == B)
		{
			HaveB += Stack.Count;
		}
	}
	if (HaveA < 1 || HaveB < 1)
	{
		return false;
	}
	auto TakeOne = [&Slots](EAstrosolItemId Id)
	{
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			if (Slots[Index].Id == Id && Slots[Index].Count > 0)
			{
				AstrosolStacks::Take(Slots, Index, 1);
				return;
			}
		}
	};
	TakeOne(A);
	TakeOne(B);
	BurnLeft = FuelSeconds > 0.0f ? FuelSeconds : 60.0f;
	return true;
}

FString AAstrosolMachine::GetCraftStatus() const
{
	if (CraftQueue.Num() == 0)
	{
		return TEXT("Idle");
	}
	const FAstrosolCraftJob& Job = CraftQueue[0];
	if (!Job.bStarted)
	{
		return TEXT("Waiting");
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId);
	const FString Title = Recipe ? Recipe->Title : FString(AstrosolItems::DisplayName(Job.OutputId));
	return FString::Printf(TEXT("%s  %.1f s"), *Title, Job.RemainingSeconds);
}

void AAstrosolMachine::RestoreSave(
	float InCharge,
	float InBurnLeft,
	const TArray<FAstrosolItemStack>& InFuel,
	const TArray<FName>& InRecipeKeys,
	const TArray<float>& InRemaining,
	const TArray<uint8>& InStarted)
{
	SetCharge(InCharge);
	BurnLeft = FMath::Max(InBurnLeft, 0.0f);
	if (Fuel)
	{
		TArray<FAstrosolItemStack>& Slots = Fuel->EditSlots();
		for (int32 Index = 0; Index < Slots.Num(); ++Index)
		{
			Slots[Index] = InFuel.IsValidIndex(Index) ? InFuel[Index] : FAstrosolItemStack();
		}
	}
	CraftQueue.Reset();
	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	for (int32 Index = 0; Index < InRecipeKeys.Num(); ++Index)
	{
		const EAstrosolRecipeId RecipeId = Content ? Content->RecipeIdForKey(InRecipeKeys[Index]) : EAstrosolRecipeId::None;
		const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
		if (!Recipe)
		{
			continue;
		}
		FAstrosolCraftJob Job;
		Job.RecipeId = Recipe->Id;
		Job.OutputId = Recipe->OutputNum > 0 ? Recipe->Outputs[0].Id : Recipe->DisplayId;
		Job.RemainingSeconds = InRemaining.IsValidIndex(Index) ? InRemaining[Index] : Recipe->Seconds;
		Job.bStarted = InStarted.IsValidIndex(Index) && InStarted[Index] != 0;
		Job.Station = Recipe->Station;
		CraftQueue.Add(Job);
	}
	RefreshTankLook();
}

float AAstrosolMachine::GetCraftProgress() const
{
	if (CraftQueue.Num() == 0 || !CraftQueue[0].bStarted)
	{
		return 0.0f;
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(CraftQueue[0].RecipeId);
	if (!Recipe || Recipe->Seconds <= 0.0f)
	{
		return 1.0f;
	}
	return FMath::Clamp(1.0f - CraftQueue[0].RemainingSeconds / Recipe->Seconds, 0.0f, 1.0f);
}

bool AAstrosolMachine::QueueRecipe(UAstrosolInventoryComponent* Inventory, EAstrosolRecipeId RecipeId, int32 Count)
{
	if (!Inventory || Count <= 0)
	{
		return false;
	}
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
	if (!Recipe || !AstrosolCraft::CrafterCanUse(static_cast<EAstrosolCraftTier>(Tier), Recipe->Tier)
		|| !AstrosolCraft::StationMatches(*Recipe, Station))
	{
		AstrosolLogFailure(
			TEXT("AstrosolMachine craft queue"),
			TEXT("AAstrosolMachine::QueueRecipe"),
			TEXT("Recipe is not offered by this machine"));
		return false;
	}
	bool bQueued = false;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (CraftQueue.Num() >= AstrosolItems::CraftQueueSlots)
		{
			break;
		}
		FAstrosolCraftJob Job;
		Job.RecipeId = Recipe->Id;
		Job.OutputId = Recipe->OutputNum > 0 ? Recipe->Outputs[0].Id : Recipe->DisplayId;
		Job.RemainingSeconds = Recipe->Seconds;
		Job.Station = Recipe->Station;
		CraftQueue.Add(Job);
		bQueued = true;
	}
	return bQueued;
}

bool AAstrosolMachine::CancelQueuedJob(int32 Index)
{
	if (!CraftQueue.IsValidIndex(Index) || CraftQueue[Index].bStarted)
	{
		return false;
	}
	CraftQueue.RemoveAt(Index);
	return true;
}

int32 AAstrosolMachine::GetMaxCrafts(UAstrosolInventoryComponent* Inventory, EAstrosolRecipeId RecipeId) const
{
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(RecipeId);
	if (!Inventory || !Recipe || !AstrosolCraft::CrafterCanUse(static_cast<EAstrosolCraftTier>(Tier), Recipe->Tier))
	{
		return 0;
	}
	int32 Affordable = MAX_int32;
	for (int32 Index = 0; Index < Recipe->InputNum; ++Index)
	{
		if (Recipe->Inputs[Index].Count > 0)
		{
			Affordable = FMath::Min(Affordable, Inventory->CountItem(Recipe->Inputs[Index].Id) / Recipe->Inputs[Index].Count);
		}
	}
	const int32 FreeSlots = AstrosolItems::CraftQueueSlots - CraftQueue.Num();
	return FMath::Max(0, FMath::Min(Affordable == MAX_int32 ? 0 : Affordable, FreeSlots));
}

void AAstrosolMachine::StepCraft(UAstrosolInventoryComponent* Inventory)
{
	if (!Inventory || CraftQueue.Num() == 0)
	{
		return;
	}
	FAstrosolCraftJob& Job = CraftQueue[0];
	const FAstrosolCraftRecipe* Recipe = AstrosolCraft::FindRecipe(Job.RecipeId);
	if (!Recipe)
	{
		CraftQueue.RemoveAt(0);
		return;
	}
	UAstrosolPowerGrid* Grid = UAstrosolPowerGrid::Get(this);
	const float Need = PowerDraw > 0.0f ? PowerDraw : 1.0f;
	if (Grid && !Grid->TryDraw(this, Need))
	{
		SetPowered(false);
		return;
	}
	SetPowered(true);

	if (!Job.bStarted)
	{
		for (int32 Index = 0; Index < Recipe->InputNum; ++Index)
		{
			if (Inventory->CountItem(Recipe->Inputs[Index].Id) < Recipe->Inputs[Index].Count)
			{
				return;
			}
		}
		for (int32 Index = 0; Index < Recipe->InputNum; ++Index)
		{
			Inventory->RemoveItem(Recipe->Inputs[Index].Id, Recipe->Inputs[Index].Count);
		}
		Job.bStarted = true;
		Job.RemainingSeconds = Recipe->Seconds;
	}

	Job.RemainingSeconds = FMath::Max(0.0f, Job.RemainingSeconds - AstrosolMachine::StepSeconds);
	if (Job.RemainingSeconds > 0.0f)
	{
		return;
	}
	for (int32 Index = 0; Index < Recipe->OutputNum; ++Index)
	{
		if (!Inventory->CanAddItem(Recipe->Outputs[Index].Id, Recipe->Outputs[Index].Count))
		{
			return;
		}
	}
	for (int32 Index = 0; Index < Recipe->OutputNum; ++Index)
	{
		Inventory->AddItem(Recipe->Outputs[Index].Id, Recipe->Outputs[Index].Count);
	}
	CraftQueue.RemoveAt(0);
}
