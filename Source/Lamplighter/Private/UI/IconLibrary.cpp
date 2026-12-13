#include "UI/IconLibrary.h"

#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogIconLibrary, Log, All);

namespace
{
	/** Key -> rooted transient texture. Rooted so Slate brushes never see a collected icon. */
	TMap<FName, TWeakObjectPtr<UTexture2D>> GIconCache;

	FString MakeIconFilename(const FName Key)
	{
		if (Key.IsNone())
		{
			return FString();
		}

		return FPaths::Combine(
			FPaths::ProjectContentDir(),
			LamplighterIcons::GetIconSubdirectory(),
			Key.ToString() + TEXT(".png"));
	}
}

const TCHAR* LamplighterIcons::GetIconSubdirectory()
{
	return TEXT("UI/Icons");
}

FString LamplighterIcons::GetIconFilename(FName Key)
{
	return MakeIconFilename(Key);
}

bool LamplighterIcons::HasIcon(FName Key)
{
	if (Key.IsNone())
	{
		return false;
	}

	if (const TWeakObjectPtr<UTexture2D>* Cached = GIconCache.Find(Key))
	{
		if (Cached->IsValid())
		{
			return true;
		}
	}

	return FPaths::FileExists(MakeIconFilename(Key));
}

UTexture2D* LamplighterIcons::GetIcon(FName Key)
{
	if (Key.IsNone() || !IsInGameThread())
	{
		return nullptr;
	}

	if (TWeakObjectPtr<UTexture2D>* Cached = GIconCache.Find(Key))
	{
		if (Cached->IsValid())
		{
			return Cached->Get();
		}
		GIconCache.Remove(Key);
	}

	const FString Filename = MakeIconFilename(Key);
	if (!FPaths::FileExists(Filename))
	{
		return nullptr;
	}

	UTexture2D* Texture = FImageUtils::ImportFileAsTexture2D(Filename);
	if (!Texture)
	{
		UE_LOG(LogIconLibrary, Warning, TEXT("Icon '%s': failed to import %s."),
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

	GIconCache.Add(Key, Texture);
	return Texture;
}

void LamplighterIcons::FlushCache()
{
	for (TPair<FName, TWeakObjectPtr<UTexture2D>>& Pair : GIconCache)
	{
		if (UTexture2D* Texture = Pair.Value.Get())
		{
			Texture->RemoveFromRoot();
			Texture->MarkAsGarbage();
		}
	}
	GIconCache.Empty();
}
