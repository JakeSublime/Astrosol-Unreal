#include "AstrosolHeldItems.h"

#include "Astrosol.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Math/RotationMatrix.h"

namespace AstrosolHeld
{
	struct FFit
	{
		EAstrosolItemId Id;
		const TCHAR* Folder;
		/** Longest side in the hand, in cm. */
		float SizeCm;
		/** Center of the model from the palm, in view axes: forward, right, up. */
		FVector Offset;
	};

	// Every model stands along +Z with its label on +Y.
	const FFit Fits[] = {
		{ EAstrosolItemId::Oxygen, TEXT("Rechargers/Oxygen"), 17.0f, FVector(2.0, -1.5, 5.5) },
		{ EAstrosolItemId::Hydrogen, TEXT("Rechargers/Hydrogen"), 17.0f, FVector(2.0, -1.5, 5.5) },
		{ EAstrosolItemId::Water, TEXT("Supplies/Water"), 15.0f, FVector(2.0, -1.5, 5.0) },
		{ EAstrosolItemId::Recharger, TEXT("Rechargers/BasicSuitRecharger"), 13.0f, FVector(2.5, -1.5, 4.0) },
		{ EAstrosolItemId::Ration, TEXT("Supplies/EmergencyRation"), 14.0f, FVector(2.0, -1.5, 5.0) },
		{ EAstrosolItemId::MedKit, TEXT("Supplies/MedKit"), 14.0f, FVector(2.0, -1.5, 5.0) },
		{ EAstrosolItemId::RepairKit, TEXT("Rechargers/SuitRepairKit"), 15.0f, FVector(3.0, -2.0, 5.0) },
	};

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

	// Turn the label toward the eye and lean the top slightly away.
	const FVector ToEye = (-SocketInView.GetLocation()).GetSafeNormal();
	const FVector Up = FVector(0.25, -0.12, 1.0).GetSafeNormal();
	const FQuat InView = FRotationMatrix::MakeFromZY(Up, ToEye).ToQuat();
	const FQuat SocketRotation = SocketInView.GetRotation();

	for (const AstrosolHeld::FFit& Fit : AstrosolHeld::Fits)
	{
		const FString Path = FString::Printf(TEXT("/Game/Astrosol/Items/%s/Meshes"), Fit.Folder);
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
		const double Longest = Bounds.IsValid ? Bounds.GetSize().GetMax() : 0.0;
		if (Longest <= UE_KINDA_SMALL_NUMBER)
		{
			AstrosolLogFailure(TEXT("AstrosolHeldItems model"), TEXT("UAstrosolHeldItems::Build"),
				FString::Printf(TEXT("No meshes in %s, so %s cannot be held"), *Path, AstrosolItems::DisplayName(Fit.Id)));
			continue;
		}

		USceneComponent* Root = NewObject<USceneComponent>(Owner);
		Root->SetupAttachment(Body, TEXT("HandSocket_R"));
		Root->SetRelativeLocationAndRotation(SocketRotation.UnrotateVector(Fit.Offset), SocketRotation.Inverse() * InView);
		Root->SetRelativeScale3D(FVector(Fit.SizeCm / Longest));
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
		Models.Add(Fit.Id, Root);
	}
}

void UAstrosolHeldItems::Show(EAstrosolItemId Id)
{
	if (Id == Shown)
	{
		return;
	}
	if (const TObjectPtr<USceneComponent>* Old = Models.Find(Shown))
	{
		AstrosolHeld::SetShown(*Old, false);
	}
	if (const TObjectPtr<USceneComponent>* Next = Models.Find(Id))
	{
		AstrosolHeld::SetShown(*Next, true);
	}
	Shown = Id;
}
