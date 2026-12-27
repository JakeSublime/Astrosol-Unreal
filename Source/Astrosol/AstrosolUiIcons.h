#pragma once

#include "CoreMinimal.h"
#include "AstrosolItemTypes.h"

class UTexture2D;

/** Loads an inventory icon. Voxel items use a UI copy of the world albedo PNG. */
UTexture2D* AstrosolLoadItemIcon(EAstrosolItemId Id);
