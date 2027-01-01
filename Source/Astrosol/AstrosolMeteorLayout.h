#pragma once

#include "CoreMinimal.h"
#include "AstrosolWorldLayout.h"

/** Packed into FAstrosolWorldFeature::Variant for a meteor. */
namespace AstrosolMeteorLayout
{
	constexpr int32 CellSize = 32;
	constexpr int32 MaterialBasalt = 0;
	constexpr int32 MaterialBreccia = 1;
	constexpr int32 MaterialGraphite = 2;
	constexpr int32 ExtraNone = 0;
	constexpr int32 ExtraGraphite = 1;
	constexpr int32 ExtraIron = 2;
	constexpr int32 ExtraCopper = 3;
	constexpr int32 ExtraGold = 4;
	constexpr int32 ExtraDiamond = 5;

	inline int32 PackVariant(int32 Material, bool bShapeB, int32 SizeClass, int32 Extra)
	{
		return (Material & 3) | ((bShapeB ? 1 : 0) << 2) | ((SizeClass & 3) << 3) | ((Extra & 7) << 5);
	}

	inline int32 MaterialOf(int32 Variant) { return Variant & 3; }
	inline bool ShapeBOf(int32 Variant) { return (Variant & 4) != 0; }
	inline int32 SizeClassOf(int32 Variant) { return (Variant >> 3) & 3; }
	inline int32 ExtraOf(int32 Variant) { return (Variant >> 5) & 7; }

	FName LayerName();
	void RegisterLayers(TArray<TSharedRef<IAstrosolWorldFeatureLayer, ESPMode::ThreadSafe>>& Out);
}
