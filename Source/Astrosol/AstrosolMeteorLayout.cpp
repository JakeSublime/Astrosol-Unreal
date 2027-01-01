#include "AstrosolMeteorLayout.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolGameConfig.h"
#include "AstrosolMoonGenerator.h"

namespace AstrosolMeteorLayoutPrivate
{
	constexpr float AuthoredDiameterM[4] = { 3.5f, 6.5f, 11.0f, 18.0f };

	int32 SizeClassForDiameter(float DiameterM)
	{
		int32 Best = 0;
		float BestDiff = FMath::Abs(DiameterM - AuthoredDiameterM[0]);
		for (int32 Index = 1; Index < 4; ++Index)
		{
			const float Diff = FMath::Abs(DiameterM - AuthoredDiameterM[Index]);
			if (Diff < BestDiff)
			{
				Best = Index;
				BestDiff = Diff;
			}
		}
		return Best;
	}

	uint32 Mix(uint32 Value)
	{
		Value ^= Value >> 16;
		Value *= 0x7feb352du;
		Value ^= Value >> 15;
		Value *= 0x846ca68bu;
		Value ^= Value >> 16;
		return Value;
	}

	class FAstrosolMeteorLayer : public IAstrosolWorldFeatureLayer
	{
	public:
		virtual FName GetName() const override { return AstrosolMeteorLayout::LayerName(); }
		virtual int32 GetCellSize() const override { return AstrosolMeteorLayout::CellSize; }
		virtual int32 GetMaxPrepareLOD() const override { return 2; }
		virtual float GetViewRange() const override
		{
			return AstrosolGameConfig::GetFloat(TEXT("meteor_range_m"), 750.0f);
		}
		virtual float GetOverhang() const override { return 16.0f; }

		virtual void BindLayout(const FAstrosolWorldLayout& Layout, int32 LayerIndex, const FAstrosolMoonGeneratorInstance& Generator) override
		{
			(void)Layout;
			(void)LayerIndex;
			BoundGenerator = &Generator;
		}

		virtual void BuildCell(const IAstrosolWorldTerrain& Terrain, FIntPoint Cell, TArray<FAstrosolWorldFeature>& Out) const override
		{
			if (!BoundGenerator)
			{
				AstrosolLogFailure(
					TEXT("AstrosolMeteorLayout generator"),
					TEXT("FAstrosolMeteorLayer::BuildCell"),
					TEXT("Meteor layer has no generator, so this cell stays empty"));
				return;
			}

			const int32 CellSize = AstrosolMeteorLayout::CellSize;
			const float MinX = static_cast<float>(Cell.X * CellSize);
			const float MinY = static_cast<float>(Cell.Y * CellSize);
			const float MaxX = MinX + static_cast<float>(CellSize);
			const float MaxY = MinY + static_cast<float>(CellSize);

			TArray<FAstrosolCraterSite> Craters;
			BoundGenerator->GatherAcceptedCraterSites(MinX - 16.0f, MinY - 16.0f, MaxX + 16.0f, MaxY + 16.0f, Craters);

			const float Share = FMath::Clamp(AstrosolGameConfig::GetFloat(TEXT("meteor_crater_share"), 0.333f), 0.0f, 1.0f);
			const float RadiusShare = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("meteor_radius_share"), 0.2f), 0.01f);
			const float MaxDiameterM = FMath::Max(AstrosolGameConfig::GetFloat(TEXT("meteor_max_diameter_m"), 23.0f), 0.7f);
			const float BuryMin = AstrosolGameConfig::GetFloat(TEXT("meteor_bury_min"), 0.1f);
			const float BuryMax = AstrosolGameConfig::GetFloat(TEXT("meteor_bury_max"), 0.45f);
			const float CaveClear = AstrosolGameConfig::GetFloat(TEXT("meteor_cave_clear_m"), 8.0f);
			const IAstrosolCaveOpenings* Openings = Terrain.GetCaveOpenings();

			for (const FAstrosolCraterSite& Crater : Craters)
			{
				if (Crater.TierIndex < 2)
				{
					continue;
				}
				if (Crater.Cx < MinX || Crater.Cx >= MaxX || Crater.Cy < MinY || Crater.Cy >= MaxY)
				{
					continue;
				}

				const uint32 Hash = Mix(static_cast<uint32>(Crater.Hash) ^ 0x51edc0deu);
				if (static_cast<float>(Hash % 1000) / 1000.0f >= Share)
				{
					continue;
				}
				if (Openings && Openings->IsNearOpening(Crater.Cx, Crater.Cy, CaveClear))
				{
					continue;
				}

				// Diameter is a share of the crater radius, and never wider than the cap.
				const float DiameterM = FMath::Clamp(Crater.Radius * RadiusShare, 0.7f, MaxDiameterM);
				const int32 SizeClass = SizeClassForDiameter(DiameterM);
				const float Scale = DiameterM / AuthoredDiameterM[SizeClass];
				const int32 Material = static_cast<int32>((Hash >> 8) % 3);
				const bool bShapeB = ((Hash >> 12) & 1) != 0;

				int32 Extra = AstrosolMeteorLayout::ExtraNone;
				if (Material == AstrosolMeteorLayout::MaterialGraphite)
				{
					const float Roll = static_cast<float>((Hash >> 16) % 1000) / 1000.0f;
					if (Roll < 0.02f)
					{
						Extra = AstrosolMeteorLayout::ExtraDiamond;
					}
					else if (Roll < 0.12f)
					{
						Extra = AstrosolMeteorLayout::ExtraGold;
					}
				}
				else
				{
					const float Roll = static_cast<float>((Hash >> 16) % 1000) / 1000.0f;
					if (Roll < 0.45f)
					{
						Extra = AstrosolMeteorLayout::ExtraGraphite;
					}
					else if (Roll < 0.80f)
					{
						Extra = AstrosolMeteorLayout::ExtraIron;
					}
					else
					{
						Extra = AstrosolMeteorLayout::ExtraCopper;
					}
				}

				const float GroundZ = Terrain.GetHeight(Crater.Cx, Crater.Cy);
				const float Bury = FMath::Lerp(BuryMin, BuryMax, static_cast<float>((Hash >> 20) % 1000) / 1000.0f);
				const float RadiusM = DiameterM * 0.5f;

				FAstrosolWorldFeature Feature;
				Feature.Key = (static_cast<uint64>(static_cast<uint32>(Crater.CellX)) << 32)
					^ (static_cast<uint64>(static_cast<uint32>(Crater.CellY)) << 8)
					^ static_cast<uint64>(Crater.TierIndex);
				Feature.Variant = AstrosolMeteorLayout::PackVariant(Material, bShapeB, SizeClass, Extra);
				Feature.Scale = Scale;
				Feature.Rotation = FQuat(FVector::UpVector, FMath::DegreesToRadians(static_cast<float>((Hash >> 4) % 360)));
				Feature.VoxelLocation = FVector(Crater.Cx, Crater.Cy, GroundZ + RadiusM * (1.0f - Bury));
				Feature.GroundZ = GroundZ;
				Out.Add(Feature);
			}
		}

	private:
		const FAstrosolMoonGeneratorInstance* BoundGenerator = nullptr;
	};
}

FName AstrosolMeteorLayout::LayerName()
{
	return FName(TEXT("Meteors"));
}

void AstrosolMeteorLayout::RegisterLayers(TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out)
{
	Out.Add(MakeShared<AstrosolMeteorLayoutPrivate::FAstrosolMeteorLayer, ESPMode::ThreadSafe>());
}
