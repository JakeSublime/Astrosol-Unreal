#include "AstrosolCableRun.h"

#include "Astrosol.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

AAstrosolCableRun::AAstrosolCableRun()
{
	PrimaryActorTick.bCanEverTick = false;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

int32 AAstrosolCableRun::UnitsForLengthCm(float LengthCm)
{
	return FMath::Max(1, FMath::CeilToInt(LengthCm / 100.0f));
}

void AAstrosolCableRun::AddMesh(UStaticMesh* MeshAsset, const FVector& Location, const FRotator& Rotation, const FVector& Scale)
{
	if (!MeshAsset)
	{
		return;
	}
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetStaticMesh(MeshAsset);
	Comp->SetWorldLocation(Location);
	Comp->SetWorldRotation(Rotation);
	Comp->SetWorldScale3D(Scale);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Comp->RegisterComponent();
	Parts.Add(Comp);
}

void AAstrosolCableRun::Setup(const FVector& InStartCm, const FVector& InEndCm)
{
	StartCm = InStartCm;
	EndCm = InEndCm;
	const FVector Delta = EndCm - StartCm;
	const float LengthCm = Delta.Size();
	LengthM = LengthCm / 100.0f;
	Units = UnitsForLengthCm(LengthCm);
	SetActorLocation((StartCm + EndCm) * 0.5f);

	UStaticMesh* Tack = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Astrosol/Items/Power/Cable/Meshes/SM_CableTack.SM_CableTack"));
	UStaticMesh* Span = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Astrosol/Items/Power/Cable/Meshes/SM_CableSpan.SM_CableSpan"));
	if (!Tack || !Span)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCableRun mesh"),
			TEXT("AAstrosolCableRun::Setup"),
			TEXT("Cable tack or span mesh is missing"));
		return;
	}

	const FRotator Along = Delta.Rotation();
	AddMesh(Tack, StartCm, Along, FVector::OneVector);
	AddMesh(Tack, EndCm, Along, FVector::OneVector);

	const int32 Spans = FMath::Max(1, Units);
	for (int32 Index = 0; Index < Spans; ++Index)
	{
		const float A = static_cast<float>(Index) / static_cast<float>(Spans);
		const float B = static_cast<float>(Index + 1) / static_cast<float>(Spans);
		const FVector From = FMath::Lerp(StartCm, EndCm, A);
		const FVector To = FMath::Lerp(StartCm, EndCm, B);
		const FVector Mid = (From + To) * 0.5f;
		const float SegCm = FVector::Dist(From, To);
		AddMesh(Span, Mid, (To - From).Rotation(), FVector(SegCm / 100.0f, 1.0f, 1.0f));
	}
}

void AAstrosolCableRun::SetupTack(const FVector& AtCm)
{
	bPreview = true;
	StartCm = AtCm;
	EndCm = AtCm;
	LengthM = 0.0f;
	Units = 0;
	SetActorLocation(AtCm);

	UStaticMesh* Tack = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Astrosol/Items/Power/Cable/Meshes/SM_CableTack.SM_CableTack"));
	if (!Tack)
	{
		AstrosolLogFailure(
			TEXT("AstrosolCableRun mesh"),
			TEXT("AAstrosolCableRun::SetupTack"),
			TEXT("Cable tack mesh is missing"));
		return;
	}
	AddMesh(Tack, AtCm, FRotator::ZeroRotator, FVector::OneVector);
}
