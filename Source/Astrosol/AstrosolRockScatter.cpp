#include "AstrosolRockScatter.h"

#include "Astrosol.h"
#include "AstrosolCaveOpenings.h"
#include "AstrosolGameConfig.h"

namespace AstrosolRockScatterPrivate
{
	constexpr int32 GroupCount = 4;
	constexpr int32 MaxRocksPerCell = 64;
	constexpr float MeshCmToVoxel = 0.01f;
	constexpr float SmallSinkFraction = 0.10f;
	constexpr float SmallNormalStepVoxels = 1.0f;
	constexpr float BoulderMaxTiltDeg = 8.0f;
	constexpr float SlopeGroundBlend = 0.5f;
	constexpr float FootprintSampleScale = 0.70f;
	constexpr float RockOverhangVoxels = 12.0f;
	constexpr float RockHeightBandPadVoxels = 12.0f;
	constexpr uint32 KeySaltA = 0xA511E9B3u;
	constexpr uint32 KeySaltB = 0x63D83595u;

	enum class EHashSalt : uint32
	{
		Count = 1,
		Shape = 2,
		PosX = 3,
		PosY = 4,
		Scale = 5,
		Yaw = 6,
		TiltYaw = 7,
		TiltDeg = 8,
		Bury = 9,
		GridX = 10,
		GridY = 11,
		GridShift = 12
	};

	struct FCandidate
	{
		uint64 Key = 0;
		int32 Shape = 0;
		int32 Slot = 0;
		float Scale = 1.0f;
		float X = 0.0f;
		float Y = 0.0f;
		float Radius = 0.0f;
		FIntPoint Cell = FIntPoint::ZeroValue;
	};

	uint32 Mix32(uint32 N)
	{
		N ^= N >> 16;
		N *= 0x7feb352du;
		N ^= N >> 15;
		N *= 0x846ca68bu;
		N ^= N >> 16;
		return N;
	}

	uint32 HashU32(int32 Seed, int32 CellX, int32 CellY, int32 Group, int32 Slot, uint32 Salt)
	{
		uint32 H = Mix32(static_cast<uint32>(Seed) + 0x9e3779b9u);
		H = Mix32(H ^ (static_cast<uint32>(CellX) * 0x85ebca6bu));
		H = Mix32(H ^ (static_cast<uint32>(CellY) * 0xc2b2ae35u));
		H = Mix32(H ^ (static_cast<uint32>(Group) * 0x27d4eb2du));
		H = Mix32(H ^ (static_cast<uint32>(Slot) * 0x165667b1u));
		H = Mix32(H ^ Salt);
		return H;
	}

	float HashUnit(int32 Seed, int32 CellX, int32 CellY, int32 Group, int32 Slot, uint32 Salt)
	{
		return static_cast<float>(HashU32(Seed, CellX, CellY, Group, Slot, Salt) & 0x00ffffffu) / 16777216.0f;
	}

	uint64 MakeKey(int32 Seed, int32 CellX, int32 CellY, int32 Group, int32 Slot)
	{
		const uint32 Hi = HashU32(Seed, CellX, CellY, Group, Slot, KeySaltA);
		const uint32 Lo = HashU32(Seed, CellX, CellY, Group, Slot, KeySaltB);
		uint64 Key = (static_cast<uint64>(Hi) << 32) | static_cast<uint64>(Lo);
		if (Key == 0)
		{
			Key = 1;
		}
		return Key;
	}

	int32 GroupIndex(AstrosolRockShapes::EGroup Group)
	{
		return static_cast<int32>(Group);
	}

	bool IsValidGroup(AstrosolRockShapes::EGroup Group)
	{
		const int32 Index = GroupIndex(Group);
		return Index >= 0 && Index < GroupCount;
	}

	bool IsBoulderGroup(AstrosolRockShapes::EGroup Group)
	{
		return Group != AstrosolRockShapes::EGroup::Small;
	}

	bool IsValidShape(int32 Shape)
	{
		return Shape >= 0 && Shape < AstrosolRockShapes::NumShapes;
	}

	void CollectGroupShapes(AstrosolRockShapes::EGroup Group, TArray<int32, TInlineAllocator<16>>& OutShapes)
	{
		OutShapes.Reset();
		for (int32 Index = 0; Index < AstrosolRockShapes::NumShapes; ++Index)
		{
			if (AstrosolRockShapes::Shapes[Index].Group == Group)
			{
				OutShapes.Add(Index);
			}
		}
	}

	float ShapeHeightCm(int32 Shape)
	{
		const AstrosolRockShapes::FShape& Def = AstrosolRockShapes::Shapes[Shape];
		return FMath::Max(Def.Max.Z - Def.Min.Z, 1.0f);
	}

	float ShapeRadiusVoxels(int32 Shape, float Scale)
	{
		const AstrosolRockShapes::FShape& Def = AstrosolRockShapes::Shapes[Shape];
		// Average half-width of the footprint. The box diagonal would cull far too many rocks.
		const float Rx = 0.5f * (Def.Max.X - Def.Min.X);
		const float Ry = 0.5f * (Def.Max.Y - Def.Min.Y);
		return 0.5f * (Rx + Ry) * Scale * MeshCmToVoxel;
	}

	float ScaledHeightVoxels(int32 Shape, float Scale)
	{
		return ShapeHeightCm(Shape) * Scale * MeshCmToVoxel;
	}

	int32 CountForCell(const FAstrosolRockSettings& Settings, FIntPoint Cell, AstrosolRockShapes::EGroup Group)
	{
		const int32 GroupId = GroupIndex(Group);
		const float Spacing = FMath::Max(Settings.SmallSpacingM, 0.5f);
		const float Rate = (Group == AstrosolRockShapes::EGroup::Small) ? 1.0f : FMath::Max(Settings.Rate[GroupId], 0.0f);
		const float Expected =
			(static_cast<float>(AstrosolRockScatter::CellSize) * static_cast<float>(AstrosolRockScatter::CellSize))
			/ (Spacing * Spacing) * Rate;
		const int32 Base = FMath::FloorToInt(Expected);
		const float Fraction = Expected - static_cast<float>(Base);
		const float Chance = HashUnit(Settings.Seed, Cell.X, Cell.Y, GroupId, 0, static_cast<uint32>(EHashSalt::Count));
		int32 Count = Base + ((Chance < Fraction) ? 1 : 0);
		if (Count > MaxRocksPerCell)
		{
			Count = MaxRocksPerCell;
		}
		return FMath::Max(Count, 0);
	}

	void BuildCandidates(
		const FAstrosolRockSettings& Settings,
		FIntPoint Cell,
		AstrosolRockShapes::EGroup Group,
		TArray<FCandidate, TInlineAllocator<MaxRocksPerCell>>& Out)
	{
		Out.Reset();
		if (!IsValidGroup(Group))
		{
			return;
		}

		TArray<int32, TInlineAllocator<16>> GroupShapes;
		CollectGroupShapes(Group, GroupShapes);
		if (GroupShapes.Num() <= 0)
		{
			return;
		}

		const int32 Count = CountForCell(Settings, Cell, Group);
		if (Count <= 0)
		{
			return;
		}

		const int32 GroupId = GroupIndex(Group);
		const int32 Cols = FMath::Max(1, FMath::CeilToInt(FMath::Sqrt(static_cast<float>(Count))));
		const int32 Rows = FMath::Max(1, FMath::DivideAndRoundUp(Count, Cols));
		const float CellSize = static_cast<float>(AstrosolRockScatter::CellSize);
		const float OriginX = static_cast<float>(Cell.X) * CellSize;
		const float OriginY = static_cast<float>(Cell.Y) * CellSize;
		const float SlotH = CellSize / static_cast<float>(Rows);
		const int32 Shift = static_cast<int32>(HashU32(Settings.Seed, Cell.X, Cell.Y, GroupId, 0, static_cast<uint32>(EHashSalt::GridShift)) % static_cast<uint32>(Rows));
		const float Var = FMath::Clamp(Settings.SizeVariation, 0.0f, 0.9f);

		for (int32 Slot = 0; Slot < Count; ++Slot)
		{
			const int32 Col = Slot % Cols;
			const int32 Row = Slot / Cols;
			// A short last row spreads across the whole width, and moves between rows per cell.
			const int32 InRow = FMath::Min(Cols, Count - Row * Cols);
			const float SlotW = CellSize / static_cast<float>(InRow);
			const float JitterX = HashUnit(Settings.Seed, Cell.X, Cell.Y, GroupId, Slot, static_cast<uint32>(EHashSalt::GridX));
			const float JitterY = HashUnit(Settings.Seed, Cell.X, Cell.Y, GroupId, Slot, static_cast<uint32>(EHashSalt::GridY));
			const float ShapePick = HashUnit(Settings.Seed, Cell.X, Cell.Y, GroupId, Slot, static_cast<uint32>(EHashSalt::Shape));
			const float ScalePick = HashUnit(Settings.Seed, Cell.X, Cell.Y, GroupId, Slot, static_cast<uint32>(EHashSalt::Scale));

			FCandidate Candidate;
			Candidate.Cell = Cell;
			Candidate.Slot = Slot;
			Candidate.Key = MakeKey(Settings.Seed, Cell.X, Cell.Y, GroupId, Slot);
			Candidate.Shape = GroupShapes[FMath::Clamp(FMath::FloorToInt(ShapePick * GroupShapes.Num()), 0, GroupShapes.Num() - 1)];
			Candidate.Scale = FMath::Clamp(1.0f + (ScalePick * 2.0f - 1.0f) * Var, 1.0f - Var, 1.0f + Var);
			Candidate.X = OriginX + (static_cast<float>(Col) + JitterX) * SlotW;
			Candidate.Y = OriginY + (static_cast<float>((Row + Shift) % Rows) + JitterY) * SlotH;
			Candidate.Radius = ShapeRadiusVoxels(Candidate.Shape, Candidate.Scale);
			Out.Add(Candidate);
		}
	}

	bool CandidateBeats(const FCandidate& Winner, AstrosolRockShapes::EGroup WinnerGroup, const FCandidate& Loser, AstrosolRockShapes::EGroup LoserGroup)
	{
		const int32 WinnerRank = GroupIndex(WinnerGroup);
		const int32 LoserRank = GroupIndex(LoserGroup);
		if (WinnerRank != LoserRank)
		{
			return WinnerRank > LoserRank;
		}
		if (Winner.Cell.X != Loser.Cell.X)
		{
			return Winner.Cell.X < Loser.Cell.X;
		}
		if (Winner.Cell.Y != Loser.Cell.Y)
		{
			return Winner.Cell.Y < Loser.Cell.Y;
		}
		return Winner.Slot < Loser.Slot;
	}

	bool FootprintsOverlap(const FCandidate& A, const FCandidate& B)
	{
		const float Dx = A.X - B.X;
		const float Dy = A.Y - B.Y;
		const float Limit = A.Radius + B.Radius;
		return (Dx * Dx + Dy * Dy) < (Limit * Limit);
	}

	bool InsideSpawnClear(const FAstrosolRockSettings& Settings, float X, float Y)
	{
		if (Settings.SpawnClearM <= 0.0f)
		{
			return false;
		}
		const float Dx = X - Settings.SpawnClearCenter.X;
		const float Dy = Y - Settings.SpawnClearCenter.Y;
		return (Dx * Dx + Dy * Dy) < (Settings.SpawnClearM * Settings.SpawnClearM);
	}

	bool InsideLandingClear(const FAstrosolRockSettings& Settings, const FCandidate& Candidate)
	{
		if (Settings.LandingClearM <= 0.0f)
		{
			return false;
		}
		const float Limit = Settings.LandingClearM + Candidate.Radius;
		return FVector2D::DistSquared(FVector2D(Candidate.X, Candidate.Y), Settings.LandingClearCenter) < Limit * Limit;
	}

	bool NearCaveOpening(const IAstrosolWorldTerrain& Terrain, const FCandidate& Candidate)
	{
		const IAstrosolCaveOpenings* Openings = Terrain.GetCaveOpenings();
		if (!Openings)
		{
			return false;
		}
		// Keep the rock footprint, plus a little extra, off the opening rim.
		const float Margin = FMath::Max(Candidate.Radius, 0.25f) + 0.5f;
		return Openings->IsNearOpening(Candidate.X, Candidate.Y, Margin);
	}

	struct FBlocker
	{
		FCandidate Candidate;
		AstrosolRockShapes::EGroup Group;
	};

	/** Boulders near Cell that could push out a rock of Group. Gathered once per cell. */
	void GatherBlockers(const IAstrosolWorldTerrain& Terrain, const FAstrosolRockSettings& Settings, FIntPoint Cell, AstrosolRockShapes::EGroup Group, TArray<FBlocker>& Out)
	{
		const int32 FirstGroup = IsBoulderGroup(Group) ? GroupIndex(Group) : GroupIndex(AstrosolRockShapes::EGroup::Volcanic);
		const int32 LastGroup = GroupIndex(AstrosolRockShapes::EGroup::Large);
		const float Margin = 12.0f;
		const float MinX = static_cast<float>(Cell.X * AstrosolRockScatter::CellSize) - Margin;
		const float MinY = static_cast<float>(Cell.Y * AstrosolRockScatter::CellSize) - Margin;
		const float MaxX = MinX + AstrosolRockScatter::CellSize + 2.0f * Margin;
		const float MaxY = MinY + AstrosolRockScatter::CellSize + 2.0f * Margin;
		TArray<FCandidate, TInlineAllocator<MaxRocksPerCell>> Neighbor;
		for (int32 OtherGroupId = FirstGroup; OtherGroupId <= LastGroup; ++OtherGroupId)
		{
			const AstrosolRockShapes::EGroup OtherGroup = static_cast<AstrosolRockShapes::EGroup>(OtherGroupId);
			for (int32 Dy = -1; Dy <= 1; ++Dy)
			{
				for (int32 Dx = -1; Dx <= 1; ++Dx)
				{
					BuildCandidates(Settings, FIntPoint(Cell.X + Dx, Cell.Y + Dy), OtherGroup, Neighbor);
					for (const FCandidate& Other : Neighbor)
					{
						if (Other.X < MinX || Other.X > MaxX || Other.Y < MinY || Other.Y > MaxY
							|| InsideSpawnClear(Settings, Other.X, Other.Y)
							|| InsideLandingClear(Settings, Other)
							|| NearCaveOpening(Terrain, Other))
						{
							continue;
						}
						Out.Add({ Other, OtherGroup });
					}
				}
			}
		}
	}

	bool OverlapsHigherPriority(const TArray<FBlocker>& Blockers, const FCandidate& Candidate, AstrosolRockShapes::EGroup Group)
	{
		for (const FBlocker& Other : Blockers)
		{
			if (Other.Candidate.Key != Candidate.Key
				&& FootprintsOverlap(Candidate, Other.Candidate)
				&& CandidateBeats(Other.Candidate, Other.Group, Candidate, Group))
			{
				return true;
			}
		}
		return false;
	}

	FVector SampleGroundNormal(const IAstrosolWorldTerrain& Terrain, float X, float Y, float Step)
	{
		const float Hx0 = Terrain.GetHeight(X - Step, Y);
		const float Hx1 = Terrain.GetHeight(X + Step, Y);
		const float Hy0 = Terrain.GetHeight(X, Y - Step);
		const float Hy1 = Terrain.GetHeight(X, Y + Step);
		const float Dx = (Hx1 - Hx0) / (2.0f * Step);
		const float Dy = (Hy1 - Hy0) / (2.0f * Step);
		const FVector Normal(-Dx, -Dy, 1.0f);
		const FVector Safe = Normal.GetSafeNormal();
		return Safe.IsNearlyZero() ? FVector::UpVector : Safe;
	}

	void PlaceSmallRock(
		const IAstrosolWorldTerrain& Terrain,
		const FAstrosolRockSettings& Settings,
		const FCandidate& Candidate,
		FAstrosolWorldFeature& Out)
	{
		const float CenterZ = Terrain.GetHeight(Candidate.X, Candidate.Y);
		const FVector Normal = SampleGroundNormal(Terrain, Candidate.X, Candidate.Y, SmallNormalStepVoxels);
		const float Yaw = HashUnit(Settings.Seed, Candidate.Cell.X, Candidate.Cell.Y, GroupIndex(AstrosolRockShapes::EGroup::Small), Candidate.Slot, static_cast<uint32>(EHashSalt::Yaw)) * UE_TWO_PI;
		const float Height = ScaledHeightVoxels(Candidate.Shape, Candidate.Scale);
		const FQuat Align = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
		const FQuat Spin(Normal, Yaw);

		Out.Key = Candidate.Key;
		Out.Variant = Candidate.Shape;
		Out.Scale = Candidate.Scale;
		Out.Rotation = (Spin * Align).GetNormalized();
		Out.VoxelLocation = FVector(Candidate.X, Candidate.Y, CenterZ) - Normal * (SmallSinkFraction * Height);
		Out.GroundZ = CenterZ;
	}

	void PlaceBoulder(
		const IAstrosolWorldTerrain& Terrain,
		const FAstrosolRockSettings& Settings,
		const FCandidate& Candidate,
		AstrosolRockShapes::EGroup Group,
		FAstrosolWorldFeature& Out)
	{
		const int32 GroupId = GroupIndex(Group);
		const float SampleR = FMath::Max(Candidate.Radius * FootprintSampleScale, 0.25f);
		const float Heights[5] = {
			Terrain.GetHeight(Candidate.X, Candidate.Y),
			Terrain.GetHeight(Candidate.X + SampleR, Candidate.Y),
			Terrain.GetHeight(Candidate.X - SampleR, Candidate.Y),
			Terrain.GetHeight(Candidate.X, Candidate.Y + SampleR),
			Terrain.GetHeight(Candidate.X, Candidate.Y - SampleR)
		};

		float MinH = Heights[0];
		float SumH = 0.0f;
		for (int32 Index = 0; Index < 5; ++Index)
		{
			MinH = FMath::Min(MinH, Heights[Index]);
			SumH += Heights[Index];
		}
		const float MeanH = SumH / 5.0f;
		const float GroundRef = FMath::Lerp(MinH, MeanH, SlopeGroundBlend);

		const float Yaw = HashUnit(Settings.Seed, Candidate.Cell.X, Candidate.Cell.Y, GroupId, Candidate.Slot, static_cast<uint32>(EHashSalt::Yaw)) * UE_TWO_PI;
		const float TiltYaw = HashUnit(Settings.Seed, Candidate.Cell.X, Candidate.Cell.Y, GroupId, Candidate.Slot, static_cast<uint32>(EHashSalt::TiltYaw)) * UE_TWO_PI;
		const float TiltDeg = HashUnit(Settings.Seed, Candidate.Cell.X, Candidate.Cell.Y, GroupId, Candidate.Slot, static_cast<uint32>(EHashSalt::TiltDeg)) * BoulderMaxTiltDeg;
		const float BuryPick = HashUnit(Settings.Seed, Candidate.Cell.X, Candidate.Cell.Y, GroupId, Candidate.Slot, static_cast<uint32>(EHashSalt::Bury));
		const float BuryMin = FMath::Min(Settings.BuryMin, Settings.BuryMax);
		const float BuryMax = FMath::Max(Settings.BuryMin, Settings.BuryMax);
		const float Bury = FMath::Lerp(BuryMin, BuryMax, BuryPick);
		const float Height = ScaledHeightVoxels(Candidate.Shape, Candidate.Scale);

		const FVector TiltAxis(FMath::Cos(TiltYaw), FMath::Sin(TiltYaw), 0.0f);
		const FQuat Tilt(TiltAxis, FMath::DegreesToRadians(TiltDeg));
		const FQuat YawQuat(FVector::UpVector, Yaw);

		Out.Key = Candidate.Key;
		Out.Variant = Candidate.Shape;
		Out.Scale = Candidate.Scale;
		Out.Rotation = (YawQuat * Tilt).GetNormalized();
		// On a steep slope, keep the burial measured at the middle within BuryMax.
		const float Base = FMath::Max(GroundRef - Bury * Height, MeanH - BuryMax * Height);
		Out.VoxelLocation = FVector(Candidate.X, Candidate.Y, Base);
		Out.GroundZ = Heights[0];
	}

	void BuildRockCell(
		const IAstrosolWorldTerrain& Terrain,
		const FAstrosolRockSettings& Settings,
		FIntPoint Cell,
		AstrosolRockShapes::EGroup Group,
		TArray<FAstrosolWorldFeature>& Out)
	{
		Out.Reset();
		if (!IsValidGroup(Group))
		{
			AstrosolLogFailure(
				TEXT("AstrosolRockScatter group"),
				TEXT("AstrosolRockScatter::BuildCell"),
				FString::Printf(TEXT("group %d is not a rock group"), GroupIndex(Group)));
			return;
		}

		TArray<FCandidate, TInlineAllocator<MaxRocksPerCell>> Candidates;
		BuildCandidates(Settings, Cell, Group, Candidates);
		Out.Reserve(Candidates.Num());
		TArray<FBlocker> Blockers;
		if (Candidates.Num() > 0)
		{
			GatherBlockers(Terrain, Settings, Cell, Group, Blockers);
		}

		for (const FCandidate& Candidate : Candidates)
		{
			if (!IsValidShape(Candidate.Shape))
			{
				AstrosolLogFailure(
					TEXT("AstrosolRockScatter shape"),
					TEXT("AstrosolRockScatter::BuildCell"),
					FString::Printf(TEXT("shape %d is outside the baked list"), Candidate.Shape));
				continue;
			}
			if ((IsBoulderGroup(Group) && InsideSpawnClear(Settings, Candidate.X, Candidate.Y))
				|| InsideLandingClear(Settings, Candidate)
				|| NearCaveOpening(Terrain, Candidate))
			{
				continue;
			}
			if (OverlapsHigherPriority(Blockers, Candidate, Group))
			{
				continue;
			}

			FAstrosolWorldFeature Feature;
			if (Group == AstrosolRockShapes::EGroup::Small)
			{
				PlaceSmallRock(Terrain, Settings, Candidate, Feature);
			}
			else
			{
				PlaceBoulder(Terrain, Settings, Candidate, Group, Feature);
			}
			Out.Add(Feature);
		}
	}

	int32 MaxPrepareLODForGroup(AstrosolRockShapes::EGroup Group)
	{
		switch (Group)
		{
		case AstrosolRockShapes::EGroup::Small:
			return 1;
		case AstrosolRockShapes::EGroup::Volcanic:
			return 3;
		case AstrosolRockShapes::EGroup::Medium:
			return 3;
		case AstrosolRockShapes::EGroup::Large:
			return 4;
		default:
			return 0;
		}
	}

	class FAstrosolRockLayer : public IAstrosolWorldFeatureLayer
	{
	public:
		FAstrosolRockLayer(const FAstrosolRockSettings& InSettings, AstrosolRockShapes::EGroup InGroup)
			: Settings(InSettings)
			, Group(InGroup)
		{
		}

		virtual FName GetName() const override
		{
			return AstrosolRockScatter::LayerName(Group);
		}

		virtual int32 GetCellSize() const override
		{
			return AstrosolRockScatter::CellSize;
		}

		virtual int32 GetMaxPrepareLOD() const override
		{
			return MaxPrepareLODForGroup(Group);
		}

		virtual float GetViewRange() const override
		{
			const int32 Index = GroupIndex(Group);
			if (Index < 0 || Index >= GroupCount)
			{
				return 0.0f;
			}
			return Settings.RangeM[Index];
		}

		virtual float GetOverhang() const override
		{
			return RockOverhangVoxels;
		}

		virtual void GetHeightBand(float TerrainMinZ, float TerrainMaxZ, float& OutMinZ, float& OutMaxZ) const override
		{
			OutMinZ = TerrainMinZ - RockHeightBandPadVoxels;
			OutMaxZ = TerrainMaxZ + RockHeightBandPadVoxels;
		}

		virtual void BuildCell(const IAstrosolWorldTerrain& Terrain, FIntPoint Cell, TArray<FAstrosolWorldFeature>& Out) const override
		{
			FAstrosolRockSettings Local = Settings;
			Local.Seed = Terrain.GetSeed();
			Local.SpawnClearCenter = Terrain.GetSpawnCenter();
			BuildRockCell(Terrain, Local, Cell, Group, Out);
		}

	private:
		FAstrosolRockSettings Settings;
		AstrosolRockShapes::EGroup Group;
	};

	float ClampLogged(const TCHAR* Key, float Value, float MinValue, float MaxValue)
	{
		const float Clamped = FMath::Clamp(Value, MinValue, MaxValue);
		if (!FMath::IsNearlyEqual(Clamped, Value))
		{
			AstrosolLogFailure(
				TEXT("AstrosolRockScatter clamp"),
				TEXT("FAstrosolRockSettings::Load"),
				FString::Printf(TEXT("%s %.4f is outside [%.4f, %.4f]; using %.4f"), Key, Value, MinValue, MaxValue, Clamped));
		}
		return Clamped;
	}

	int32 ClampLoggedInt(const TCHAR* Key, int32 Value, int32 MinValue, int32 MaxValue)
	{
		const int32 Clamped = FMath::Clamp(Value, MinValue, MaxValue);
		if (Clamped != Value)
		{
			AstrosolLogFailure(
				TEXT("AstrosolRockScatter clamp"),
				TEXT("FAstrosolRockSettings::Load"),
				FString::Printf(TEXT("%s %d is outside [%d, %d]; using %d"), Key, Value, MinValue, MaxValue, Clamped));
		}
		return Clamped;
	}
}

FAstrosolRockSettings FAstrosolRockSettings::Load()
{
	using namespace AstrosolRockScatterPrivate;

	FAstrosolRockSettings Settings;
	Settings.Seed = AstrosolGameConfig::GetWorldSeed();
	Settings.SmallSpacingM = ClampLogged(TEXT("rocks_small_spacing_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_small_spacing_m"), 11.0f), 4.0f, 80.0f);
	Settings.Rate[0] = 1.0f;
	Settings.Rate[1] = ClampLogged(TEXT("rocks_rate_volcanic"), AstrosolGameConfig::GetFloat(TEXT("rocks_rate_volcanic"), 0.1f), 0.0f, 1.0f);
	Settings.Rate[2] = ClampLogged(TEXT("rocks_rate_medium"), AstrosolGameConfig::GetFloat(TEXT("rocks_rate_medium"), 0.33f), 0.0f, 1.0f);
	Settings.Rate[3] = ClampLogged(TEXT("rocks_rate_large"), AstrosolGameConfig::GetFloat(TEXT("rocks_rate_large"), 0.1f), 0.0f, 1.0f);
	Settings.RangeM[0] = ClampLogged(TEXT("rocks_range_small_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_range_small_m"), 125.0f), 8.0f, 2000.0f);
	Settings.RangeM[1] = ClampLogged(TEXT("rocks_range_volcanic_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_range_volcanic_m"), 175.0f), 8.0f, 2000.0f);
	Settings.RangeM[2] = ClampLogged(TEXT("rocks_range_medium_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_range_medium_m"), 350.0f), 8.0f, 2000.0f);
	Settings.RangeM[3] = ClampLogged(TEXT("rocks_range_large_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_range_large_m"), 750.0f), 8.0f, 2000.0f);
	Settings.CollisionRangeM = ClampLogged(TEXT("rocks_collision_range_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_collision_range_m"), 60.0f), 0.0f, 500.0f);
	Settings.ShadowRangeM = ClampLogged(TEXT("rocks_shadow_range_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_shadow_range_m"), 200.0f), 0.0f, 2000.0f);
	Settings.SizeVariation = ClampLogged(TEXT("rocks_size_variation"), AstrosolGameConfig::GetFloat(TEXT("rocks_size_variation"), 0.33f), 0.0f, 0.9f);
	Settings.BuryMin = ClampLogged(TEXT("rocks_bury_min"), AstrosolGameConfig::GetFloat(TEXT("rocks_bury_min"), 0.1f), 0.0f, 1.0f);
	Settings.BuryMax = ClampLogged(TEXT("rocks_bury_max"), AstrosolGameConfig::GetFloat(TEXT("rocks_bury_max"), 0.8f), 0.0f, 1.0f);
	if (Settings.BuryMin > Settings.BuryMax)
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockScatter bury"),
			TEXT("FAstrosolRockSettings::Load"),
			FString::Printf(TEXT("rocks_bury_min %.4f is above rocks_bury_max %.4f; swapping them"), Settings.BuryMin, Settings.BuryMax));
		Swap(Settings.BuryMin, Settings.BuryMax);
	}
	Settings.UncoverNeeded = ClampLogged(TEXT("rocks_uncover_needed"), AstrosolGameConfig::GetFloat(TEXT("rocks_uncover_needed"), 0.8f), 0.0f, 1.0f);
	Settings.SpawnClearM = ClampLogged(TEXT("rocks_spawn_clear_m"), AstrosolGameConfig::GetFloat(TEXT("rocks_spawn_clear_m"), 12.0f), 0.0f, 200.0f);
	Settings.MineSeconds = ClampLogged(TEXT("rocks_mine_seconds"), AstrosolGameConfig::GetFloat(TEXT("rocks_mine_seconds"), 1.0f), 0.05f, 120.0f);
	Settings.MineReferenceSize = ClampLogged(TEXT("rocks_mine_reference_size"), AstrosolGameConfig::GetFloat(TEXT("rocks_mine_reference_size"), 0.293f), 0.01f, 20.0f);
	Settings.MineExponent = ClampLogged(TEXT("rocks_mine_exponent"), AstrosolGameConfig::GetFloat(TEXT("rocks_mine_exponent"), 0.8f), 0.0f, 4.0f);
	Settings.DropBase = ClampLogged(TEXT("rocks_drop_base"), AstrosolGameConfig::GetFloat(TEXT("rocks_drop_base"), 1.5f), 0.0f, 100.0f);
	Settings.DropScale = ClampLogged(TEXT("rocks_drop_scale"), AstrosolGameConfig::GetFloat(TEXT("rocks_drop_scale"), 1.5f), 0.0f, 100.0f);
	Settings.DropMin = ClampLoggedInt(TEXT("rocks_drop_min"), AstrosolGameConfig::GetInt(TEXT("rocks_drop_min"), 2), 0, 200);
	Settings.DropMax = ClampLoggedInt(TEXT("rocks_drop_max"), AstrosolGameConfig::GetInt(TEXT("rocks_drop_max"), 40), 0, 200);
	if (Settings.DropMin > Settings.DropMax)
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockScatter drops"),
			TEXT("FAstrosolRockSettings::Load"),
			FString::Printf(TEXT("rocks_drop_min %d is above rocks_drop_max %d; swapping them"), Settings.DropMin, Settings.DropMax));
		Swap(Settings.DropMin, Settings.DropMax);
	}
	return Settings;
}

FName AstrosolRockScatter::LayerName(AstrosolRockShapes::EGroup Group)
{
	switch (Group)
	{
	case AstrosolRockShapes::EGroup::Small:
		return FName(TEXT("Rocks.Small"));
	case AstrosolRockShapes::EGroup::Volcanic:
		return FName(TEXT("Rocks.Volcanic"));
	case AstrosolRockShapes::EGroup::Medium:
		return FName(TEXT("Rocks.Medium"));
	case AstrosolRockShapes::EGroup::Large:
		return FName(TEXT("Rocks.Large"));
	default:
		AstrosolLogFailure(
			TEXT("AstrosolRockScatter layer"),
			TEXT("AstrosolRockScatter::LayerName"),
			FString::Printf(TEXT("group %d is not a rock group"), static_cast<int32>(Group)));
		return NAME_None;
	}
}

void AstrosolRockScatter::RegisterLayers(
	const FAstrosolRockSettings& Settings,
	TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out)
{
	using namespace AstrosolRockScatterPrivate;

	Out.Add(MakeShared<FAstrosolRockLayer, ESPMode::ThreadSafe>(Settings, AstrosolRockShapes::EGroup::Small));
	Out.Add(MakeShared<FAstrosolRockLayer, ESPMode::ThreadSafe>(Settings, AstrosolRockShapes::EGroup::Volcanic));
	Out.Add(MakeShared<FAstrosolRockLayer, ESPMode::ThreadSafe>(Settings, AstrosolRockShapes::EGroup::Medium));
	Out.Add(MakeShared<FAstrosolRockLayer, ESPMode::ThreadSafe>(Settings, AstrosolRockShapes::EGroup::Large));
}

float AstrosolRockScatter::VolumeM3(int32 Shape, float Scale)
{
	if (!AstrosolRockScatterPrivate::IsValidShape(Shape))
	{
		AstrosolLogFailure(
			TEXT("AstrosolRockScatter volume"),
			TEXT("AstrosolRockScatter::VolumeM3"),
			FString::Printf(TEXT("shape %d is outside the baked list"), Shape));
		return 0.0f;
	}
	const float SafeScale = FMath::Max(Scale, 0.0f);
	return AstrosolRockShapes::Shapes[Shape].VolumeM3 * SafeScale * SafeScale * SafeScale;
}

float AstrosolRockScatter::MineSeconds(const FAstrosolRockSettings& Settings, int32 Shape, float Scale)
{
	const float Volume = VolumeM3(Shape, Scale);
	const float Size = (Volume > 0.0f) ? FMath::Pow(Volume, 1.0f / 3.0f) : 0.0f;
	const float Reference = FMath::Max(Settings.MineReferenceSize, 0.01f);
	const float Ratio = Size / Reference;
	return Settings.MineSeconds * FMath::Pow(Ratio, Settings.MineExponent);
}

int32 AstrosolRockScatter::DropCount(const FAstrosolRockSettings& Settings, int32 Shape, float Scale)
{
	const float Volume = VolumeM3(Shape, Scale);
	const float Raw = Settings.DropBase + Settings.DropScale * FMath::Sqrt(FMath::Max(Volume, 0.0f));
	const int32 Rounded = FMath::RoundToInt(Raw);
	const int32 Lo = FMath::Min(Settings.DropMin, Settings.DropMax);
	const int32 Hi = FMath::Max(Settings.DropMin, Settings.DropMax);
	return FMath::Clamp(Rounded, Lo, Hi);
}
