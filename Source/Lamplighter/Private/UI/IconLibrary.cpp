#include "UI/IconLibrary.h"

#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogIconLibrary, Log, All);

namespace
{
	/** Rooted transient textures, keyed by "<subdirectory>/<key>". */
	TMap<FName, TWeakObjectPtr<UTexture2D>> GFileTextureCache;

	FString MakeFilename(const FName Key, const TCHAR* Subdirectory)
	{
		if (Key.IsNone())
		{
			return FString();
		}

		return FPaths::Combine(
			FPaths::ProjectContentDir(),
			Subdirectory,
			Key.ToString() + TEXT(".png"));
	}

	FName MakeCacheKey(const FName Key, const TCHAR* Subdirectory)
	{
		return FName(*FString::Printf(TEXT("%s/%s"), Subdirectory, *Key.ToString()));
	}

	UTexture2D* LoadUiTexture(const FName Key, const TCHAR* Subdirectory)
	{
		if (Key.IsNone() || !IsInGameThread())
		{
			return nullptr;
		}

		const FName CacheKey = MakeCacheKey(Key, Subdirectory);
		if (TWeakObjectPtr<UTexture2D>* Cached = GFileTextureCache.Find(CacheKey))
		{
			if (Cached->IsValid())
			{
				return Cached->Get();
			}
			GFileTextureCache.Remove(CacheKey);
		}

		const FString Filename = MakeFilename(Key, Subdirectory);
		if (!FPaths::FileExists(Filename))
		{
			return nullptr;
		}

		UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(Filename);
		if (!Texture)
		{
			UE_LOG(LogIconLibrary, Warning, TEXT("UI texture '%s': failed to import %s."),
				*Key.ToString(), *Filename);
			return nullptr;
		}

		// UI sampling: no mips, clamped edges, bilinear filtering, sRGB.
		Texture->SRGB = true;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->NeverStream = true;
		Texture->LODGroup = TEXTUREGROUP_UI;
		Texture->UpdateResource();
		Texture->AddToRoot();

		GFileTextureCache.Add(CacheKey, Texture);
		return Texture;
	}
}

const TCHAR* LamplighterIcons::GetIconSubdirectory()
{
	return TEXT("UI/Icons");
}

const TCHAR* LamplighterIcons::GetPanelSubdirectory()
{
	return TEXT("UI/Panels");
}

const TCHAR* LamplighterIcons::GetOverlaySubdirectory()
{
	return TEXT("UI/Overlays");
}

FString LamplighterIcons::GetIconFilename(FName Key)
{
	return MakeFilename(Key, GetIconSubdirectory());
}

FString LamplighterIcons::GetPanelFilename(FName Key)
{
	return MakeFilename(Key, GetPanelSubdirectory());
}

FString LamplighterIcons::GetOverlayFilename(FName Key)
{
	return MakeFilename(Key, GetOverlaySubdirectory());
}

bool LamplighterIcons::HasIcon(FName Key)
{
	if (Key.IsNone())
	{
		return false;
	}

	if (const TWeakObjectPtr<UTexture2D>* Cached = GFileTextureCache.Find(
		MakeCacheKey(Key, GetIconSubdirectory())))
	{
		if (Cached->IsValid())
		{
			return true;
		}
	}

	return FPaths::FileExists(GetIconFilename(Key));
}

UTexture2D* LamplighterIcons::GetIcon(FName Key)
{
	return LoadUiTexture(Key, GetIconSubdirectory());
}

UTexture2D* LamplighterIcons::GetPanel(FName Key)
{
	return LoadUiTexture(Key, GetPanelSubdirectory());
}

UTexture2D* LamplighterIcons::GetOverlay(FName Key)
{
	return LoadUiTexture(Key, GetOverlaySubdirectory());
}

void LamplighterIcons::FlushCache()
{
	for (TPair<FName, TWeakObjectPtr<UTexture2D>>& Pair : GFileTextureCache)
	{
		if (UTexture2D* Texture = Pair.Value.Get())
		{
			Texture->RemoveFromRoot();
			Texture->MarkAsGarbage();
		}
	}
	GFileTextureCache.Empty();
}
