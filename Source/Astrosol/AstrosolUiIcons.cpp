#include "AstrosolUiIcons.h"

#include "Astrosol.h"
#include "AstrosolContentRegistry.h"
#include "Engine/Texture2D.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "TextureResource.h"

namespace AstrosolUiIcons
{
	TMap<uint16, TWeakObjectPtr<UTexture2D>> LoadedIcons;
	TSet<uint16> FailedIcons;
	int32 CachedGeneration = INDEX_NONE;

	void SyncGeneration()
	{
		UAstrosolContentRegistry* Content = UAstrosolContentRegistry::Get();
		const int32 Generation = Content ? Content->GetLoadGeneration() : INDEX_NONE;
		if (Generation != CachedGeneration)
		{
			LoadedIcons.Reset();
			FailedIcons.Reset();
			CachedGeneration = Generation;
		}
	}

	UTexture2D* MakeUiTextureFromPng(const FString& Path, EAstrosolItemId Id)
	{
		TArray<uint8> Compressed;
		if (!FFileHelper::LoadFileToArray(Compressed, *Path))
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons png"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Could not read voxel albedo %s for %s"), *Path, AstrosolItems::DisplayName(Id)));
			return nullptr;
		}

		IImageWrapperModule& ImageWrapperModule = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		TSharedPtr<IImageWrapper> Wrapper = ImageWrapperModule.CreateImageWrapper(EImageFormat::PNG);
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Compressed.GetData(), Compressed.Num()))
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons png decode"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Could not decode voxel albedo %s for %s"), *Path, AstrosolItems::DisplayName(Id)));
			return nullptr;
		}

		TArray64<uint8> Raw;
		if (!Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw))
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons png pixels"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Could not read pixels from %s for %s"), *Path, AstrosolItems::DisplayName(Id)));
			return nullptr;
		}

		const int32 Width = Wrapper->GetWidth();
		const int32 Height = Wrapper->GetHeight();
		if (Width <= 0 || Height <= 0 || Raw.Num() < static_cast<int64>(Width) * Height * 4)
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons png size"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Voxel albedo %s had size %dx%d"), *Path, Width, Height));
			return nullptr;
		}

		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
		if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() == 0)
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons texture"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Could not create a UI texture for %s"), AstrosolItems::DisplayName(Id)));
			return nullptr;
		}

		Texture->CompressionSettings = TC_EditorIcon;
		Texture->SRGB = true;
		Texture->LODGroup = TEXTUREGROUP_UI;
		Texture->Filter = TF_Bilinear;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		void* Pixels = Mip.BulkData.Lock(LOCK_READ_WRITE);
		if (!Pixels)
		{
			AstrosolLogFailure(
				TEXT("AstrosolUiIcons lock"),
				TEXT("AstrosolUiIcons::MakeUiTextureFromPng"),
				FString::Printf(TEXT("Could not lock UI pixels for %s"), AstrosolItems::DisplayName(Id)));
			return nullptr;
		}
		FMemory::Memcpy(Pixels, Raw.GetData(), static_cast<SIZE_T>(Width) * Height * 4);
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		Texture->AddToRoot();
		return Texture;
	}
}

UTexture2D* AstrosolLoadItemIcon(EAstrosolItemId Id)
{
	AstrosolUiIcons::SyncGeneration();
	const uint16 Key = static_cast<uint16>(Id);
	if (Id == EAstrosolItemId::None)
	{
		return nullptr;
	}
	if (AstrosolUiIcons::FailedIcons.Contains(Key))
	{
		return nullptr;
	}
	if (TWeakObjectPtr<UTexture2D>* Cached = AstrosolUiIcons::LoadedIcons.Find(Key))
	{
		if (Cached->IsValid())
		{
			return Cached->Get();
		}
	}

	const TCHAR* PngRelative = AstrosolItems::VoxelAlbedoPng(Id);
	if (PngRelative && PngRelative[0] != 0)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / PngRelative);
		if (UTexture2D* UiTexture = AstrosolUiIcons::MakeUiTextureFromPng(Path, Id))
		{
			AstrosolUiIcons::LoadedIcons.Add(Key, UiTexture);
			return UiTexture;
		}
	}

	const TCHAR* IconPath = AstrosolItems::IconPath(Id);
	if (IconPath && IconPath[0] != 0)
	{
		if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, IconPath))
		{
			AstrosolUiIcons::LoadedIcons.Add(Key, Texture);
			return Texture;
		}
	}

	AstrosolUiIcons::FailedIcons.Add(Key);
	AstrosolLogFailure(
		TEXT("AstrosolUiIcons missing"),
		TEXT("AstrosolLoadItemIcon"),
		FString::Printf(TEXT("Missing icon for %s"), AstrosolItems::DisplayName(Id)));
	return nullptr;
}
