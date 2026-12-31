#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/WorldSubsystem.h"
#include "AstrosolMinimap.generated.h"

class UTexture2D;
struct FAstrosolMinimapState;

/** A symbol on the minimap. Waypoints and other map features can be added as more of these. */
struct FAstrosolMapMarker
{
	FVector2D WorldCm = FVector2D::ZeroVector;
	FString Label;
};

/**
 * The shared minimap drawn on the wrist display and the drop pod's NAV screen.
 * Terrain is read on a background worker, and only while a screen asks for the map.
 * The image has world +X (north) to the right and world +Y down.
 */
UCLASS()
class ASTROSOL_API UAstrosolMinimapSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UAstrosolMinimapSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	/**
	 * Keeps the map current around FeetCm. Cheap enough for every frame.
	 * bFixedGround shades from that spot on the surface and never switches underground.
	 * Returns true when the image changed.
	 */
	bool Update(const FVector& FeetCm, bool bFixedGround);
	void NotifyTerrainEdited(const FVector& WorldCm);

	/** Null until the first image is ready. */
	const FSlateBrush* GetBrush() const { return bHasImage ? &Brush : nullptr; }
	/** World position of the image's top-left corner and the length of its side. */
	FVector2D GetImageMinCm() const { return ImageMinCm; }
	double GetImageSideCm() const { return ImageSideCm; }
	/** Meters from the center to the nearest edge of the view. */
	float GetRangeM() const { return RangeM; }
	bool IsUnderground() const { return bUnderground; }
	const TArray<FAstrosolMapMarker>& GetMarkers() const { return Markers; }

private:
	UPROPERTY()
	TObjectPtr<UTexture2D> Texture;

	TSharedPtr<FAstrosolMinimapState> State;
	FSlateBrush Brush;
	TArray<FAstrosolMapMarker> Markers;
	FVector2D ImageMinCm = FVector2D::ZeroVector;
	double ImageSideCm = 1.0;
	float RangeM = 60.0f;
	float ShadeM = 15.0f;
	float ShadedAt = 0.0f;
	bool bHasImage = false;
	bool bUnderground = false;
	bool bDisabled = false;

	bool Start();
	void Shade(float RefZ);
};
