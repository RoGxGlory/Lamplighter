// LAMPLIGHTER - file-backed UI icons (UI-01f).
//
// Item icons used to reuse a block texture (an iron ingot showed iron ore). The authored PNGs
// live in Content/UI/Icons and are imported on first use as transient UI textures. This keeps
// the icons editable without a reimport step and avoids one .uasset per icon while the set is
// still being iterated on. `FItemDefinition::IconPath` (a real UTexture2D asset) still wins when
// one exists, so the assets can be migrated later without touching the call sites.

#pragma once

#include "CoreMinimal.h"

class UTexture2D;

namespace LamplighterIcons
{
	/** Directory scanned for `<key>.png`, relative to the project Content directory. */
	LAMPLIGHTER_API const TCHAR* GetIconSubdirectory();

	/** Directory scanned for authored nine-slice panel skins. */
	LAMPLIGHTER_API const TCHAR* GetPanelSubdirectory();

	/** Directory scanned for full-screen UI overlays (blood, etc.). */
	LAMPLIGHTER_API const TCHAR* GetOverlaySubdirectory();

	/** True when `<key>.png` exists. Does not create a texture. */
	LAMPLIGHTER_API bool HasIcon(FName Key);

	/**
	 * Cached icon texture for `Key`, or null when the PNG is missing or the import failed.
	 * Game Thread only: the first call imports the file and creates a UObject.
	 */
	LAMPLIGHTER_API UTexture2D* GetIcon(FName Key);

	/** Cached panel texture for `Key` under `UI/Panels`. Game Thread only. */
	LAMPLIGHTER_API UTexture2D* GetPanel(FName Key);

	/** Cached full-screen overlay texture for `Key` under `UI/Overlays`. Game Thread only. */
	LAMPLIGHTER_API UTexture2D* GetOverlay(FName Key);

	/** Full path of `<key>.png`. Empty for a None key. */
	LAMPLIGHTER_API FString GetIconFilename(FName Key);

	/** Full path of the panel `<key>.png`. Empty for a None key. */
	LAMPLIGHTER_API FString GetPanelFilename(FName Key);

	/** Full path of the overlay `<key>.png`. Empty for a None key. */
	LAMPLIGHTER_API FString GetOverlayFilename(FName Key);

	/** Drops every cached texture (tests / live tuning). */
	LAMPLIGHTER_API void FlushCache();
}
