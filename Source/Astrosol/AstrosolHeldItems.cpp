#include "AstrosolHeldItems.h"

#include "Astrosol.h"
#include "AstrosolContentRegistry.h"
#include "AstrosolItemDefinition.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Math/RotationMatrix.h"
#include "Misc/Paths.h"

namespace AstrosolHeld
{
	void SetShown(USceneComponent* Root, bool bShow)
	{
		Root->SetVisibility(bShow, true);
		Root->SetHiddenInGame(!bShow, true);
	}
}

void UAstrosolHeldItems::Build(USkeletalMeshComponent* Body, const FTransform& SocketInView)
{
	AActor* Owner = Body ? Body->GetOwner() : nullptr;
	IAssetRegistry* Registry = IAssetRegistry::Get();
	if (!Owner || !Registry || !Body->DoesSocketExist(TEXT("HandSocket_R")))
	{
		AstrosolLogFailure(TEXT("AstrosolHeldItems setup"), TEXT("UAstrosolHeldItems::Build"),
			TEXT("The suit, its HandSocket_R, or the asset registry is missing, so consumables cannot be held"));
		return;
	}

	ModelRoots.Reset();
	ModelIndexById.Reset();
	Shown = EAstrosolItemId::None;

	// Turn the label toward the eye and lean the top slightly away.
	const FVector ToEye = (-SocketInView.GetLocation()).GetSafeNormal();
	const FVector Up = FVector(0.25, -0.12, 1.0).GetSafeNormal();
	const FQuat InView = FRotationMatrix::MakeFromZY(Up, ToEye).ToQuat();
	const FQuat SocketRotation = SocketInView.GetRotation();

	UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
	if (!Content)
	{
		AstrosolLogFailure(TEXT("AstrosolHeldItems content"), TEXT("UAstrosolHeldItems::Build"),
			TEXT("Content registry is missing, so held models cannot be built"));
		return;
	}

	TArray<EAstrosolItemId> Ids;
	Content->GetAllItems(Ids);
	for (const EAstrosolItemId Id : Ids)
	{
		const UAstrosolItemDefinition* Item = Content->FindItem(Content->KeyForItemId(Id));
		if (!Item || !Item->bHasHeld)
		{
			continue;
		}

		const FString Path = Item->HeldMeshes;
		TArray<FAssetData> Assets;
		Registry->GetAssetsByPath(FName(*Path), Assets, false);
		if (Assets.IsEmpty())
		{
			// The editor may still be scanning when play starts.
			Registry->ScanPathsSynchronous({ Path }, false);
			Registry->GetAssetsByPath(FName(*Path), Assets, false);
		}

		TArray<UStaticMesh*> Meshes;
		FBox Bounds(ForceInit);
		for (const FAssetData& Asset : Assets)
		{
			if (UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset()))
			{
				Meshes.Add(Mesh);
				Bounds += Mesh->GetBoundingBox();
			}
		}
		FString PreferMesh = Item->MachineMesh;
		if (PreferMesh.IsEmpty())
		{
			PreferMesh = Item->BuildMesh;
		}
		if (!PreferMesh.IsEmpty() && Meshes.Num() > 1)
		{
			const FString PreferName = FPaths::GetBaseFilename(PreferMesh);
			TArray<UStaticMesh*> Kept;
			FBox PreferBounds(ForceInit);
			for (UStaticMesh* Mesh : Meshes)
			{
				if (Mesh && Mesh->GetName() == PreferName)
				{
					Kept.Add(Mesh);
					PreferBounds += Mesh->GetBoundingBox();
				}
			}
			if (Kept.Num() > 0)
			{
				Meshes = MoveTemp(Kept);
				Bounds = PreferBounds;
			}
		}
		const double Longest = Bounds.IsValid ? Bounds.GetSize().GetMax() : 0.0;
		if (Longest <= UE_KINDA_SMALL_NUMBER)
		{
			AstrosolLogFailure(TEXT("AstrosolHeldItems model"), TEXT("UAstrosolHeldItems::Build"),
				FString::Printf(TEXT("No meshes in %s, so %s cannot be held"), *Path, AstrosolItems::DisplayName(Id)));
			continue;
		}

		USceneComponent* Root = NewObject<USceneComponent>(Owner);
		Root->SetupAttachment(Body, TEXT("HandSocket_R"));
		Root->SetRelativeLocationAndRotation(SocketRotation.UnrotateVector(Item->HeldOffset), SocketRotation.Inverse() * InView);
		Root->SetRelativeScale3D(FVector(Item->HeldSizeCm / Longest));
		Root->RegisterComponent();

		for (UStaticMesh* Mesh : Meshes)
		{
			UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
			Part->SetStaticMesh(Mesh);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCanEverAffectNavigation(false);
			Part->bUseAsOccluder = false;
			Part->SetupAttachment(Root);
			Part->SetRelativeLocation(-Bounds.GetCenter());
			Part->RegisterComponent();
		}
		AstrosolHeld::SetShown(Root, false);
		ModelIndexById.Add(static_cast<uint16>(Id), ModelRoots.Num());
		ModelRoots.Add(Root);
	}
}

void UAstrosolHeldItems::Show(EAstrosolItemId Id)
{
	if (Id == Shown)
	{
		return;
	}
	if (const int32* OldIndex = ModelIndexById.Find(static_cast<uint16>(Shown)))
	{
		if (ModelRoots.IsValidIndex(*OldIndex) && ModelRoots[*OldIndex])
		{
			AstrosolHeld::SetShown(ModelRoots[*OldIndex], false);
		}
	}
	if (const int32* NextIndex = ModelIndexById.Find(static_cast<uint16>(Id)))
	{
		if (ModelRoots.IsValidIndex(*NextIndex) && ModelRoots[*NextIndex])
		{
			AstrosolHeld::SetShown(ModelRoots[*NextIndex], true);
		}
	}
	Shown = Id;
}
