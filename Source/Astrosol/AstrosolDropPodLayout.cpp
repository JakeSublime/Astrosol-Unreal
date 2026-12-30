#include "AstrosolDropPodLayout.h"

#include "AstrosolGameConfig.h"
#include "AstrosolSkyRig.h"

namespace AstrosolDropPodLayoutPrivate
{
	constexpr uint64 SiteKey = 1;
	constexpr float SearchStep = 1.0f;
	constexpr float FootRadius = 1.3f;
	constexpr float MaxSearchRadius = 64.0f;
	// A small cost per meter keeps the pod near the start when two spots are equally flat.
	constexpr float DistanceCost = 0.002f;

	float Spread(const IAstrosolWorldTerrain& Terrain, double X, double Y, float Radius, float Center, float& OutLowest)
	{
		float Lowest = Center;
		float Highest = Center;
		for (int32 Index = 0; Index < 8; ++Index)
		{
			const float Angle = UE_TWO_PI * (static_cast<float>(Index) + 0.5f) / 8.0f;
			const float Height = Terrain.GetHeight(X + Radius * FMath::Cos(Angle), Y + Radius * FMath::Sin(Angle));
			Lowest = FMath::Min(Lowest, Height);
			Highest = FMath::Max(Highest, Height);
		}
		OutLowest = Lowest;
		return Highest - Lowest;
	}

	class FAstrosolDropPodLayer : public IAstrosolWorldFeatureLayer
	{
	public:
		explicit FAstrosolDropPodLayer(const FAstrosolDropPodSite& InSite) : Site(InSite) {}

		virtual FName GetName() const override { return AstrosolDropPodLayout::LayerName(); }
		virtual int32 GetCellSize() const override { return AstrosolDropPodLayout::CellSize; }
		virtual int32 GetMaxPrepareLOD() const override { return 4; }
		virtual float GetViewRange() const override { return 750.0f; }
		virtual float GetOverhang() const override { return Site.SearchRadiusM + Site.ClearRadiusM; }

		virtual void BuildCell(const IAstrosolWorldTerrain& Terrain, FIntPoint Cell, TArray<FAstrosolWorldFeature>& Out) const override
		{
			const FVector2D Spawn = Terrain.GetSpawnCenter();
			if (Cell != AstrosolDropPodLayout::CellFor(Spawn))
			{
				return;
			}

			const FQuat Rotation(FVector::UpVector, FMath::DegreesToRadians(Site.YawDeg));
			const FVector Forward = Rotation.GetForwardVector();
			const FVector Right = Rotation.GetRightVector();

			const int32 Steps = FMath::FloorToInt(Site.SearchRadiusM / SearchStep);
			float BestCost = TNumericLimits<float>::Max();
			FVector2D Best = Spawn;
			float BestGround = Terrain.GetHeight(Spawn.X, Spawn.Y);
			float BestSeat = BestGround;

			for (int32 Iy = -Steps; Iy <= Steps; ++Iy)
			{
				for (int32 Ix = -Steps; Ix <= Steps; ++Ix)
				{
					const FVector2D Offset(Ix * SearchStep, Iy * SearchStep);
					const float Distance = static_cast<float>(Offset.Size());
					if (Distance > Site.SearchRadiusM)
					{
						continue;
					}
					const FVector2D At = Spawn + Offset;
					const float Center = Terrain.GetHeight(At.X, At.Y);
					float Lowest = Center;
					float Unused = Center;
					float Cost = Spread(Terrain, At.X, At.Y, FootRadius, Center, Lowest);
					Cost += 0.5f * Spread(Terrain, At.X, At.Y, FootRadius * 2.0f, Center, Unused);
					// Ground in front of the hatch, where the hatch and the player land.
					for (int32 Ahead = 2; Ahead <= 5; ++Ahead)
					{
						for (int32 Across = -1; Across <= 1; ++Across)
						{
							const FVector Probe = Forward * static_cast<double>(Ahead) + Right * (1.5 * Across);
							Cost += 0.1f * FMath::Abs(Terrain.GetHeight(At.X + Probe.X, At.Y + Probe.Y) - Center);
						}
					}
					Cost += DistanceCost * Distance;
					if (Cost < BestCost)
					{
						BestCost = Cost;
						Best = At;
						BestGround = Center;
						BestSeat = FMath::Lerp(Lowest, Center, 0.5f);
					}
				}
			}

			FAstrosolWorldFeature& Feature = Out.AddDefaulted_GetRef();
			Feature.Key = SiteKey;
			Feature.Rotation = Rotation;
			Feature.VoxelLocation = FVector(Best.X, Best.Y, BestSeat);
			Feature.GroundZ = BestGround;
		}

	private:
		FAstrosolDropPodSite Site;
	};
}

FAstrosolDropPodSite FAstrosolDropPodSite::Load()
{
	FAstrosolDropPodSite Site;
	Site.bEnabled = AstrosolGameConfig::GetInt(TEXT("drop_pod_enabled"), 1) != 0;
	Site.SearchRadiusM = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("drop_pod_search_radius_m"), 12.0f), 0.0f, AstrosolDropPodLayoutPrivate::MaxSearchRadius);
	Site.ClearRadiusM = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("drop_pod_clear_radius_m"), 6.0f), 0.0f, 32.0f);
	const float SunYaw = static_cast<float>(AAstrosolSkyRig::GetStartSunDirection().Rotation().Yaw);
	Site.YawDeg = FRotator3f::NormalizeAxis(SunYaw + AstrosolGameConfig::GetFloat(TEXT("drop_pod_sun_angle_deg"), 110.0f));
	return Site;
}

FName AstrosolDropPodLayout::LayerName()
{
	static const FName Name(TEXT("DropPod"));
	return Name;
}

FIntPoint AstrosolDropPodLayout::CellFor(const FVector2D& SpawnCenter)
{
	return FIntPoint(
		FMath::FloorToInt32(SpawnCenter.X / static_cast<double>(CellSize)),
		FMath::FloorToInt32(SpawnCenter.Y / static_cast<double>(CellSize)));
}

void AstrosolDropPodLayout::RegisterLayers(const FAstrosolDropPodSite& Site, TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out)
{
	if (Site.bEnabled)
	{
		Out.Add(MakeShared<AstrosolDropPodLayoutPrivate::FAstrosolDropPodLayer, ESPMode::ThreadSafe>(Site));
	}
}
