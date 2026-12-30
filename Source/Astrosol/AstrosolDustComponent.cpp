#include "AstrosolDustComponent.h"

#include "Astrosol.h"
#include "AstrosolDustMap.h"
#include "AstrosolGameConfig.h"
#include "AstrosolSkyRig.h"
#include "AstrosolTerrainShadow.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "RHITypes.h"

namespace AstrosolDust
{
	const TCHAR* FogMaterialPath = TEXT("/Game/Astrosol/Sky/Materials/M_DustFog.M_DustFog");
	const TCHAR* MoteMaterialPath = TEXT("/Game/Astrosol/Sky/Materials/M_DustMote.M_DustMote");
	const TCHAR* CubeMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	constexpr float FogCubeScale = 40.0f;
	constexpr int32 FogSortPriority = 5;
	constexpr int32 MoteSortPriority = 6;
	constexpr int32 MoteGrid = 64;
	constexpr int32 MoteCapSane = 8192;
	constexpr float ClockWrapSeconds = 36000.0f;
	constexpr float GroundToleranceCm = 100.0f;
	constexpr float MoteBoundsScale = 100000.0f;
	constexpr float DustRefSnapCm = 100.0f;
	constexpr float DefaultRefZCm = 200000.0f;

	TWeakObjectPtr<UAstrosolDustComponent> CachedDust;

	bool SameVec(const FLinearColor& A, const FLinearColor& B)
	{
		return A.R == B.R && A.G == B.G && A.B == B.B && A.A == B.A;
	}

	FVector SnapRef(const FVector& CameraCm)
	{
		return FVector(
			FMath::GridSnap(CameraCm.X, static_cast<double>(DustRefSnapCm)),
			FMath::GridSnap(CameraCm.Y, static_cast<double>(DustRefSnapCm)),
			FMath::GridSnap(CameraCm.Z, static_cast<double>(DustRefSnapCm)));
	}
}

UAstrosolDustComponent::UAstrosolDustComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UAstrosolDustComponent::~UAstrosolDustComponent() = default;

UAstrosolDustComponent* UAstrosolDustComponent::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}

	UWorld* World = WorldContext->GetWorld();
	if (!World && GEngine)
	{
		World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull);
	}
	if (!World)
	{
		return nullptr;
	}

	if (UAstrosolDustComponent* Cached = AstrosolDust::CachedDust.Get())
	{
		if (Cached->GetWorld() == World)
		{
			return Cached;
		}
	}

	for (TActorIterator<AAstrosolSkyRig> It(World); It; ++It)
	{
		if (UAstrosolDustComponent* Dust = It->FindComponentByClass<UAstrosolDustComponent>())
		{
			AstrosolDust::CachedDust = Dust;
			return Dust;
		}
	}
	return nullptr;
}

void UAstrosolDustComponent::BeginPlay()
{
	Super::BeginPlay();
	AstrosolDust::CachedDust = this;
	ReadConfig();
	if (!bEnabled)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		bEnabled = false;
		return;
	}

	EnsureMeshes();
	WriteGlowParams();
}

void UAstrosolDustComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (DustMap)
	{
		DustMap->Shutdown();
		DustMap.Reset();
	}
	if (AstrosolDust::CachedDust.Get() == this)
	{
		AstrosolDust::CachedDust.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UAstrosolDustComponent::ReadConfig()
{
	bEnabled = AstrosolGameConfig::GetInt(TEXT("dust_enabled"), 1) != 0;
	const float DayMinutes = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("day_length_minutes"), 10.0f), 0.1f);
	const float FadeOnSixty = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_fade_seconds"), 60.0f), 0.0f);
	FadeSeconds = FadeOnSixty * DayMinutes / 60.0f;

	SunRads = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("sun_rads"), 7.0f), 0.0f);
	GiantRads = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("giant_rads"), 2.3f), 0.0f);
	SunScale = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_sun_scale"), 1.0f), 0.0f);
	GiantScale = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_giant_scale"), 1.0f), 0.0f);
	SunFullSwing = SunRads * SunScale;
	GiantFullSwing = GiantRads * GiantScale;
	MotesPerRad = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_motes_per_rad"), 85.7f), 0.0f);

	DustDensity = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_density"), 0.002875f), 0.0f);
	DustHeightM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_height_m"), 20.0f), 0.01f);
	DustMaxOpacity = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("dust_max_opacity"), 0.97f), 0.0f, 1.0f);
	DustNearSkipM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_near_skip_m"), 0.42f), 0.0f);

	const FLinearColor Color = AstrosolGameConfig::GetColor(
		TEXT("dust_color"),
		FLinearColor(0.549f, 0.522f, 0.478f, 1.0f));
	const float Brightness = AstrosolGameConfig::GetFloat(TEXT("dust_brightness"), 1.0f);
	DustColor = FLinearColor(Color.R, Color.G, Color.B, Brightness);

	const FLinearColor Tint = AstrosolGameConfig::GetColor(
		TEXT("dust_giant_tint"),
		FLinearColor(0.86f, 1.0f, 0.92f, 1.0f));
	const float GiantBrightness = AstrosolGameConfig::GetFloat(TEXT("dust_giant_brightness"), 0.3f);
	GiantTint = FLinearColor(Tint.R, Tint.G, Tint.B, GiantBrightness);

	FogLook = FLinearColor(
		AstrosolGameConfig::GetFloat(TEXT("dust_sun_glow"), 0.6f),
		AstrosolGameConfig::GetFloat(TEXT("dust_sun_glow_focus"), 6.0f),
		AstrosolGameConfig::GetFloat(TEXT("dust_grain"), 0.48f),
		AstrosolGameConfig::GetFloat(TEXT("dust_patches"), 0.3f));
	FogMarch = FLinearColor(
		AstrosolGameConfig::GetFloat(TEXT("dust_rise_speed"), 0.08f),
		static_cast<float>(FMath::Max(AstrosolGameConfig::GetInt(TEXT("dust_steps"), 32), 1)),
		FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_blend_m"), 80.0f), 0.0f),
		0.0f);

	MoteCap = FMath::Clamp(AstrosolGameConfig::GetInt(TEXT("dust_motes_max"), 2400), 0, AstrosolDust::MoteCapSane);
	MoteAreaM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_mote_area_m"), 48.0f), 0.01f);
	MoteSizeM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_mote_size_cm"), 2.6f), 0.0f) / 100.0f;
	MoteLife = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_mote_life"), 3.2f), 0.01f);
	MoteSpawn = FLinearColor(
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_spawn_min_m"), 0.15f),
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_spawn_max_m"), 1.55f),
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_rise_min"), 0.10f),
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_rise_max"), 0.28f));
	MoteLook = FLinearColor(
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_drift"), 0.06f),
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_opacity"), 0.72f),
		FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_mote_full_rads"), 9.3f), 0.01f),
		AstrosolGameConfig::GetFloat(TEXT("dust_mote_brightness"), 0.6f));

	FogBand = FLinearColor(0.0f, 0.0f, DustMaxOpacity, DustNearSkipM);
	HazeGlow = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_haze_glow"), 0.10f), 0.0f);
	MoteHalo = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("dust_mote_halo"), 0.22f), 0.0f);
	FogGlow = FLinearColor(HazeGlow, GlowShade, 0.0f, 0.0f);
	MoteGlow = FLinearColor(MoteHalo, GlowShade, 0.0f, 0.0f);
	DustRef = FVector(0.0, 0.0, AstrosolDust::DefaultRefZCm);
}

void UAstrosolDustComponent::SetGlowShade(float ShadeMul)
{
	GlowShade = FMath::Clamp(ShadeMul, 0.0f, 1.0f);
	FogGlow = FLinearColor(HazeGlow, GlowShade, 0.0f, 0.0f);
	MoteGlow = FLinearColor(MoteHalo, GlowShade, 0.0f, 0.0f);
	WriteGlowParams();
}

void UAstrosolDustComponent::WriteGlowParams()
{
	if (bFogReady)
	{
		WriteChanged(FogMid, FogFogGlow, TEXT("FogGlow"), FogGlow);
	}
	if (bMoteReady)
	{
		WriteChanged(MoteMid, MoteMoteGlow, TEXT("MoteGlow"), MoteGlow);
	}
}

void UAstrosolDustComponent::ApplyDustLook(UPrimitiveComponent* Mesh) const
{
	if (!Mesh)
	{
		return;
	}
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	Mesh->SetCastContactShadow(false);
	Mesh->SetCastInsetShadow(false);
	Mesh->SetCastHiddenShadow(false);
	Mesh->SetCastFarShadow(false);
	Mesh->SetAffectDistanceFieldLighting(false);
	Mesh->SetAffectDynamicIndirectLighting(false);
	Mesh->SetAffectIndirectLightingWhileHidden(false);
	Mesh->SetReceivesDecals(false);
	Mesh->SetVisibleInRayTracing(false);
	Mesh->SetEmissiveLightSource(false);
	Mesh->bCastDynamicShadow = false;
	Mesh->bCastStaticShadow = false;
	Mesh->bCastVolumetricTranslucentShadow = false;
	Mesh->bUseAsOccluder = false;
	Mesh->bNeverDistanceCull = true;
	Mesh->SetCachedMaxDrawDistance(0.0f);
	Mesh->MarkRenderStateDirty();
}

void UAstrosolDustComponent::EnsureMeshes()
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		AstrosolLogFailure(
			TEXT("AstrosolDust owner"),
			TEXT("UAstrosolDustComponent::EnsureMeshes"),
			TEXT("Dust component has no owner, so the fog and mote meshes cannot be created"));
		return;
	}

	FogMaterial = LoadObject<UMaterialInterface>(nullptr, AstrosolDust::FogMaterialPath);
	if (!FogMaterial)
	{
		if (!bLoggedMissingFogMaterial)
		{
			bLoggedMissingFogMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolDust fog material"),
				TEXT("UAstrosolDustComponent::EnsureMeshes"),
				TEXT("M_DustFog failed to load, so airborne dust fog is off"));
		}
	}

	MoteMaterial = LoadObject<UMaterialInterface>(nullptr, AstrosolDust::MoteMaterialPath);
	if (!MoteMaterial)
	{
		if (!bLoggedMissingMoteMaterial)
		{
			bLoggedMissingMoteMaterial = true;
			AstrosolLogFailure(
				TEXT("AstrosolDust mote material"),
				TEXT("UAstrosolDustComponent::EnsureMeshes"),
				TEXT("M_DustMote failed to load, so dust motes are off"));
		}
	}

	if (FogMaterial)
	{
		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, AstrosolDust::CubeMeshPath);
		if (!CubeMesh)
		{
			if (!bLoggedMissingCube)
			{
				bLoggedMissingCube = true;
				AstrosolLogFailure(
					TEXT("AstrosolDust fog mesh"),
					TEXT("UAstrosolDustComponent::EnsureMeshes"),
					TEXT("Engine cube mesh failed to load, so airborne dust fog is off"));
			}
		}
		else
		{
			FogMesh = NewObject<UStaticMeshComponent>(Owner, TEXT("DustFog"));
			if (!FogMesh)
			{
				if (!bLoggedMissingFogMesh)
				{
					bLoggedMissingFogMesh = true;
					AstrosolLogFailure(
						TEXT("AstrosolDust fog mesh"),
						TEXT("UAstrosolDustComponent::EnsureMeshes"),
						TEXT("Failed to create the dust fog cube"));
				}
			}
			else
			{
				FogMesh->SetupAttachment(Owner->GetRootComponent());
				FogMesh->RegisterComponent();
				FogMesh->SetStaticMesh(CubeMesh);
				FogMesh->SetUsingAbsoluteLocation(true);
				FogMesh->SetUsingAbsoluteRotation(true);
				FogMesh->SetUsingAbsoluteScale(true);
				FogMesh->SetWorldScale3D(FVector(AstrosolDust::FogCubeScale));
				FogMesh->SetWorldRotation(FRotator::ZeroRotator);
				ApplyDustLook(FogMesh);
				FogMesh->SetTranslucentSortPriority(AstrosolDust::FogSortPriority);
				FogMid = FogMesh->CreateDynamicMaterialInstance(0, FogMaterial);
				if (!FogMid)
				{
					if (!bLoggedMissingFogMaterial)
					{
						bLoggedMissingFogMaterial = true;
						AstrosolLogFailure(
							TEXT("AstrosolDust fog material"),
							TEXT("UAstrosolDustComponent::EnsureMeshes"),
							TEXT("Dust fog dynamic material failed to create, so airborne dust fog is off"));
					}
					FogMesh->SetVisibility(false);
					FogMesh->SetHiddenInGame(true);
				}
				else
				{
					bFogReady = true;
					FogMesh->SetVisibility(false);
					FogMesh->SetHiddenInGame(true);
				}
			}
		}
	}

	if (MoteMaterial && MoteCap > 0)
	{
		MoteMesh = NewObject<UProceduralMeshComponent>(Owner, TEXT("DustMotes"));
		if (!MoteMesh)
		{
			if (!bLoggedMissingMoteMesh)
			{
				bLoggedMissingMoteMesh = true;
				AstrosolLogFailure(
					TEXT("AstrosolDust mote mesh"),
					TEXT("UAstrosolDustComponent::EnsureMeshes"),
					TEXT("Failed to create the dust mote mesh"));
			}
		}
		else
		{
			MoteMesh->SetupAttachment(Owner->GetRootComponent());
			MoteMesh->RegisterComponent();
			MoteMesh->SetUsingAbsoluteLocation(true);
			MoteMesh->SetUsingAbsoluteRotation(true);
			MoteMesh->SetUsingAbsoluteScale(true);
			MoteMesh->SetWorldTransform(FTransform::Identity);
			ApplyDustLook(MoteMesh);
			MoteMesh->SetTranslucentSortPriority(AstrosolDust::MoteSortPriority);
			MoteMesh->SetBoundsScale(AstrosolDust::MoteBoundsScale);
			MoteMid = MoteMesh->CreateDynamicMaterialInstance(0, MoteMaterial);
			if (!MoteMid)
			{
				if (!bLoggedMissingMoteMaterial)
				{
					bLoggedMissingMoteMaterial = true;
					AstrosolLogFailure(
						TEXT("AstrosolDust mote material"),
						TEXT("UAstrosolDustComponent::EnsureMeshes"),
						TEXT("Dust mote dynamic material failed to create, so dust motes are off"));
				}
				MoteMesh->SetVisibility(false);
				MoteMesh->SetHiddenInGame(true);
			}
			else
			{
				MoteMesh->SetMaterial(0, MoteMid);
				BuildMoteMesh();
				bMoteReady = true;
				MoteMesh->SetVisibility(false);
				MoteMesh->SetHiddenInGame(true);
			}
		}
	}
}

void UAstrosolDustComponent::BuildMoteMesh()
{
	if (!MoteMesh || MoteCap <= 0)
	{
		return;
	}

	const int32 VertCount = MoteCap * 4;
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0;
	TArray<FColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Vertices.Reserve(VertCount);
	Triangles.Reserve(MoteCap * 6);
	Normals.Reserve(VertCount);
	UV0.Reserve(VertCount);
	Colors.Reserve(VertCount);
	Tangents.Reserve(VertCount);

	const FVector2D Corners[4] = {
		FVector2D(0.0, 0.0),
		FVector2D(1.0, 0.0),
		FVector2D(1.0, 1.0),
		FVector2D(0.0, 1.0)
	};

	for (int32 Index = 0; Index < MoteCap; ++Index)
	{
		const float LocalX = static_cast<float>(Index % AstrosolDust::MoteGrid);
		const float LocalY = static_cast<float>(Index / AstrosolDust::MoteGrid);
		const int32 Base = Vertices.Num();
		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			Vertices.Add(FVector(LocalX, LocalY, static_cast<float>(Corner)));
			Normals.Add(FVector::UpVector);
			UV0.Add(Corners[Corner]);
			Colors.Add(FColor::White);
			Tangents.Add(FProcMeshTangent(1.0f, 0.0f, 0.0f));
		}
		Triangles.Add(Base);
		Triangles.Add(Base + 1);
		Triangles.Add(Base + 2);
		Triangles.Add(Base);
		Triangles.Add(Base + 2);
		Triangles.Add(Base + 3);
	}

	MoteMesh->CreateMeshSection(0, Vertices, Triangles, Normals, UV0, Colors, Tangents, false);
	MoteMesh->SetBoundsScale(AstrosolDust::MoteBoundsScale);
}

void UAstrosolDustComponent::EnsureMap(const FVector& CameraCm)
{
	if (bMapInited)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	DustRef = AstrosolDust::SnapRef(CameraCm);
	if (!DustMap)
	{
		DustMap = MakeShared<FAstrosolDustMap>();
	}
	DustMap->Init(World, DustRef);
	bMapInited = true;
}

TSharedPtr<const FAstrosolTerrainHeights, ESPMode::ThreadSafe> UAstrosolDustComponent::TerrainHeights() const
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return nullptr;
	}
	if (const UAstrosolTerrainShadowComponent* Shadow = Owner->FindComponentByClass<UAstrosolTerrainShadowComponent>())
	{
		return Shadow->GetHeights();
	}
	return nullptr;
}

FLinearColor UAstrosolDustComponent::RectFromField(const FAstrosolDustField& Field) const
{
	const double ExtentCm = static_cast<double>(Field.Size) * Field.TexelCm;
	const float ExtentM = static_cast<float>(ExtentCm / 100.0);
	const float MinXM = static_cast<float>((Field.OriginCm.X - DustRef.X) / 100.0);
	const float MinYM = static_cast<float>((Field.OriginCm.Y - DustRef.Y) / 100.0);
	const float InvExtent = ExtentM > 0.0f ? 1.0f / ExtentM : 0.0f;
	return FLinearColor(MinXM, MinYM, InvExtent, ExtentM);
}

void UAstrosolDustComponent::RefreshFogBand()
{
	float Lowest = 0.0f;
	float Highest = 0.0f;
	if (bNearInstalled && bFarInstalled)
	{
		Lowest = FMath::Min(NearMinHeightM, FarMinHeightM);
		Highest = FMath::Max(NearMaxHeightM, FarMaxHeightM);
	}
	else if (bNearInstalled)
	{
		Lowest = NearMinHeightM;
		Highest = NearMaxHeightM;
	}
	else if (bFarInstalled)
	{
		Lowest = FarMinHeightM;
		Highest = FarMaxHeightM;
	}
	FogBand = FLinearColor(Lowest, Highest, DustMaxOpacity, DustNearSkipM);
}

bool UAstrosolDustComponent::UploadMap(
	TObjectPtr<UTexture2D>& Texture,
	const TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe>& Field,
	const TCHAR* Name)
{
	if (!Field || Field->Size <= 0 || Field->Texels.Num() != Field->Size * Field->Size)
	{
		if (!bLoggedMapUpload)
		{
			bLoggedMapUpload = true;
			AstrosolLogFailure(
				TEXT("AstrosolDust map upload"),
				TEXT("UAstrosolDustComponent::UploadMap"),
				FString::Printf(TEXT("%s has the wrong size and was dropped"), Name));
		}
		return false;
	}

	if (!Texture || Texture->GetSizeX() != Field->Size || Texture->GetSizeY() != Field->Size)
	{
		UTexture2D* Created = UTexture2D::CreateTransient(Field->Size, Field->Size, PF_FloatRGBA);
		if (!Created)
		{
			if (!bLoggedMapUpload)
			{
				bLoggedMapUpload = true;
				AstrosolLogFailure(
					TEXT("AstrosolDust map upload"),
					TEXT("UAstrosolDustComponent::UploadMap"),
					FString::Printf(TEXT("Could not create the %s texture"), Name));
			}
			return false;
		}
		Created->SRGB = false;
		Created->Filter = TF_Bilinear;
		Created->AddressX = TA_Clamp;
		Created->AddressY = TA_Clamp;
		Created->NeverStream = true;
		Created->UpdateResource();
		Texture = Created;
	}

	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Field->Size, Field->Size);
	const uint32 Pitch = static_cast<uint32>(Field->Size) * sizeof(FFloat16Color);
	Texture->UpdateTextureRegions(
		0,
		1,
		Region,
		Pitch,
		sizeof(FFloat16Color),
		reinterpret_cast<uint8*>(const_cast<FFloat16Color*>(Field->Texels.GetData())),
		[Field, Region](uint8*, const FUpdateTextureRegion2D*)
		{
			delete Region;
		});
	return true;
}

void UAstrosolDustComponent::WriteChanged(
	UMaterialInstanceDynamic* Mid,
	FWrittenVec& Cache,
	const TCHAR* Name,
	const FLinearColor& Value)
{
	if (!Mid)
	{
		return;
	}
	if (Cache.bSet && AstrosolDust::SameVec(Cache.Value, Value))
	{
		return;
	}
	Mid->SetVectorParameterValue(Name, Value);
	Cache.Value = Value;
	Cache.bSet = true;
}

void UAstrosolDustComponent::WriteTexture(UMaterialInstanceDynamic* Mid, const TCHAR* Name, UTexture2D* Texture)
{
	if (Mid && Texture)
	{
		Mid->SetTextureParameterValue(Name, Texture);
	}
}

void UAstrosolDustComponent::WriteSharedParams()
{
	const FLinearColor Ref(DustRef.X, DustRef.Y, DustRef.Z, 0.0f);
	const FLinearColor Strength(SunEased, GiantEased, DustDensity, DustHeightM);
	const FLinearColor SunDir(LastTowardSun.X, LastTowardSun.Y, LastTowardSun.Z, ClockSeconds);

	if (bFogReady)
	{
		WriteChanged(FogMid, FogDustRef, TEXT("DustRef"), Ref);
		WriteChanged(FogMid, FogNearRect, TEXT("NearRect"), NearRect);
		WriteChanged(FogMid, FogDustStrength, TEXT("DustStrength"), Strength);
		WriteChanged(FogMid, FogSunDir, TEXT("SunDir"), SunDir);
		WriteChanged(FogMid, FogDustColor, TEXT("DustColor"), DustColor);
		WriteChanged(FogMid, FogGiantTint, TEXT("GiantTint"), GiantTint);
		WriteChanged(FogMid, FogFogGlow, TEXT("FogGlow"), FogGlow);
	}
	if (bMoteReady)
	{
		WriteChanged(MoteMid, MoteDustRef, TEXT("DustRef"), Ref);
		WriteChanged(MoteMid, MoteNearRect, TEXT("NearRect"), NearRect);
		WriteChanged(MoteMid, MoteDustStrength, TEXT("DustStrength"), Strength);
		WriteChanged(MoteMid, MoteSunDir, TEXT("SunDir"), SunDir);
		WriteChanged(MoteMid, MoteDustColor, TEXT("DustColor"), DustColor);
		WriteChanged(MoteMid, MoteGiantTint, TEXT("GiantTint"), GiantTint);
		const FLinearColor Params(MoteCount, MoteAreaM, MoteSizeM, MoteLife);
		WriteChanged(MoteMid, MoteMoteParams, TEXT("MoteParams"), Params);
		WriteChanged(MoteMid, MoteMoteSpawn, TEXT("MoteSpawn"), MoteSpawn);
		WriteChanged(MoteMid, MoteMoteLook, TEXT("MoteLook"), MoteLook);
		WriteChanged(MoteMid, MoteMoteGlow, TEXT("MoteGlow"), MoteGlow);
	}
}

void UAstrosolDustComponent::WriteFogInstallParams()
{
	if (!bFogReady)
	{
		return;
	}
	WriteChanged(FogMid, FogFarRect, TEXT("FarRect"), FarRect);
	WriteChanged(FogMid, FogFogBand, TEXT("FogBand"), FogBand);
	WriteChanged(FogMid, FogFogLook, TEXT("FogLook"), FogLook);
	WriteChanged(FogMid, FogFogMarch, TEXT("FogMarch"), FogMarch);
	WriteChanged(FogMid, FogNearRect, TEXT("NearRect"), NearRect);
}

void UAstrosolDustComponent::InstallFinishedMap()
{
	if (!DustMap)
	{
		return;
	}

	TSharedPtr<const FAstrosolDustField, ESPMode::ThreadSafe> Field;
	bool bFar = false;
	if (!DustMap->TakeFinished(Field, bFar) || !Field)
	{
		return;
	}

	if (bFar)
	{
		if (!UploadMap(FarTexture, Field, TEXT("far dust map")))
		{
			return;
		}
		FarRect = RectFromField(*Field);
		FarMinHeightM = Field->MinHeightM;
		FarMaxHeightM = Field->MaxHeightM;
		bFarInstalled = true;
		WriteTexture(FogMid, TEXT("FarMap"), FarTexture);
	}
	else
	{
		if (!UploadMap(NearTexture, Field, TEXT("near dust map")))
		{
			return;
		}
		NearRect = RectFromField(*Field);
		NearMinHeightM = Field->MinHeightM;
		NearMaxHeightM = Field->MaxHeightM;
		bNearInstalled = true;
		WriteTexture(FogMid, TEXT("NearMap"), NearTexture);
		WriteTexture(MoteMid, TEXT("NearMap"), NearTexture);
	}

	RefreshFogBand();
	WriteFogInstallParams();
	if (bMoteReady)
	{
		WriteChanged(MoteMid, MoteNearRect, TEXT("NearRect"), NearRect);
	}
}

void UAstrosolDustComponent::EaseStrength(float& Current, float Target, float FullSwing, float DeltaSeconds)
{
	Target = FMath::Max(Target, 0.0f);
	if (FadeSeconds <= 0.0f || FullSwing <= 0.0f)
	{
		Current = Target;
		return;
	}
	Current = FMath::FInterpConstantTo(Current, Target, DeltaSeconds, FullSwing / FadeSeconds);
	Current = FMath::Max(Current, 0.0f);
}

void UAstrosolDustComponent::PlaceMeshes(const FVector& CameraCm)
{
	if (FogMesh && bFogReady)
	{
		FogMesh->SetWorldLocation(CameraCm);
		FogMesh->SetWorldRotation(FRotator::ZeroRotator);
		FogMesh->SetWorldScale3D(FVector(AstrosolDust::FogCubeScale));
	}
	if (MoteMesh && bMoteReady)
	{
		MoteMesh->SetWorldLocation(CameraCm);
		MoteMesh->SetWorldRotation(FRotator::ZeroRotator);
		MoteMesh->SetWorldScale3D(FVector::OneVector);
	}
}

void UAstrosolDustComponent::SetMeshesVisible(bool bVisible)
{
	if (bMeshesVisible == bVisible)
	{
		return;
	}
	bMeshesVisible = bVisible;
	if (FogMesh && bFogReady)
	{
		FogMesh->SetVisibility(bVisible);
		FogMesh->SetHiddenInGame(!bVisible);
	}
	if (MoteMesh && bMoteReady)
	{
		MoteMesh->SetVisibility(bVisible);
		MoteMesh->SetHiddenInGame(!bVisible);
	}
}

void UAstrosolDustComponent::UpdateDust(
	const FVector& CameraCm,
	const FVector& TowardSun,
	const FVector& TowardGiant,
	float SunLampFraction,
	float GiantLampFraction,
	float DeltaSeconds)
{
	if (!bEnabled || !HasBegunPlay())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}

	EnsureMap(CameraCm);
	if (!DustMap)
	{
		if (!bLoggedMissingMap)
		{
			bLoggedMissingMap = true;
			AstrosolLogFailure(
				TEXT("AstrosolDust map"),
				TEXT("UAstrosolDustComponent::UpdateDust"),
				TEXT("Dust map failed to start, so airborne dust stays off"));
		}
		return;
	}

	LastTowardSun = TowardSun.GetSafeNormal();
	LastTowardGiant = TowardGiant.GetSafeNormal();
	if (LastTowardSun.SizeSquared() < 0.000001f)
	{
		LastTowardSun = FVector::UpVector;
	}
	if (LastTowardGiant.SizeSquared() < 0.000001f)
	{
		LastTowardGiant = FVector::UpVector;
	}

	const float SunRadiation = SunRads * FMath::Max(SunLampFraction, 0.0f) * SunScale;
	const float GiantRadiation = GiantRads * FMath::Max(GiantLampFraction, 0.0f) * GiantScale;
	const float SunTarget = bNearInstalled ? SunRadiation : 0.0f;
	const float GiantTarget = bNearInstalled ? GiantRadiation : 0.0f;

	if (!bNearInstalled)
	{
		SunEased = 0.0f;
		GiantEased = 0.0f;
	}
	else if (!bStartedAtFull)
	{
		// The first dust after load appears at full strength.
		bStartedAtFull = true;
		SunEased = SunTarget;
		GiantEased = GiantTarget;
	}
	else
	{
		EaseStrength(SunEased, SunTarget, SunFullSwing, DeltaSeconds);
		EaseStrength(GiantEased, GiantTarget, GiantFullSwing, DeltaSeconds);
	}

	if (DeltaSeconds > 0.0f)
	{
		ClockSeconds = FMath::Fmod(ClockSeconds + DeltaSeconds, AstrosolDust::ClockWrapSeconds);
		if (ClockSeconds < 0.0f)
		{
			ClockSeconds += AstrosolDust::ClockWrapSeconds;
		}
	}

	const float Total = SunEased + GiantEased;
	MoteCount = FMath::Clamp(MotesPerRad * Total, 0.0f, static_cast<float>(MoteCap));

	FAstrosolDustMapInput Input;
	Input.CameraCm = CameraCm;
	Input.TowardSun = LastTowardSun;
	Input.TowardGiant = LastTowardGiant;
	Input.bSunActive = SunRadiation > 0.0f || SunEased > 0.0f;
	Input.bGiantActive = GiantRadiation > 0.0f || GiantEased > 0.0f;
	Input.Heights = TerrainHeights();
	Input.FadeSeconds = FadeSeconds;
	DustMap->Update(Input, DeltaSeconds);

	InstallFinishedMap();

	const bool bShow = Total > 0.0f;
	SetMeshesVisible(bShow);
	if (bShow)
	{
		PlaceMeshes(CameraCm);
		WriteSharedParams();
	}
	else
	{
		WriteGlowParams();
	}
}

void UAstrosolDustComponent::NotifyTerrainEdited(const FVector& WorldCm)
{
	if (DustMap)
	{
		DustMap->NotifyTerrainEdited(WorldCm);
	}
}

float UAstrosolDustComponent::GetSkyDustStrength() const
{
	return SunEased + GiantEased;
}

float UAstrosolDustComponent::GetDustStrengthAt(const FVector& WorldCm) const
{
	if (!bEnabled || !DustMap || !bNearInstalled)
	{
		return 0.0f;
	}

	float SunExp = 0.0f;
	float GiantExp = 0.0f;
	double GroundCm = 0.0;
	if (!DustMap->Sample(WorldCm, SunExp, GiantExp, GroundCm))
	{
		return 0.0f;
	}

	if (WorldCm.Z < GroundCm - AstrosolDust::GroundToleranceCm)
	{
		return 0.0f;
	}

	const float HeightM = FMath::Max(static_cast<float>((WorldCm.Z - GroundCm) / 100.0), 0.0f);
	if (HeightM >= DustHeightM)
	{
		return 0.0f;
	}

	const float Falloff = 1.0f - HeightM / DustHeightM;
	return (SunExp * SunEased + GiantExp * GiantEased) * Falloff;
}
