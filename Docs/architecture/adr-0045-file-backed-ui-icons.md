# ADR-0045: File-backed UI icons imported at runtime

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/UI/IconLibrary.h`
- `Source/Lamplighter/Private/UI/IconLibrary.cpp`
- `Source/Lamplighter/Private/Items/ItemRegistry.cpp`
- `Source/Lamplighter/Private/ChunkActor.cpp`
- `Config/DefaultGame.ini`
- `Content/UI/Icons/`
- `Tools/process_ui_icons.py`
- `production/evidence/ui-01f-authored-icons-2026-12-13.md`

## Context

Every non-block item icon reused a block texture: an iron ingot showed iron ore, gold showed gold
ore, sticks showed planks, and the crafted/power blocks (crafting table, furnace, generator, lamp,
battery, cable) showed unrelated block faces. The UI reads icons through two entry points —
`FItemRegistry::GetIcon` and `AChunkActor::GetBlockIconTexture` — used by the HUD, inventory,
crafting panel, recipe book, container panel and furnace panel.

The 15 icons were generated in the Gemini web app as flat-magenta-background images. The project
needs them in the UI now, while the set is still being iterated, and the art must remain editable
by a designer without a C++ or editor-import step each time.

## Decision

1. **Authored PNGs keyed by item key.** `Content/UI/Icons/<key>.png` uses the same stable keys as
   `Config/Items.json` (`iron_ingot`, `generator`, …). Crafted/power blocks are mapped from their
   block id inside `GetBlockIconTexture`.
2. **Import at runtime, once, through `FImageUtils::ImportFileAsTexture2D`.** `UI/IconLibrary`
   imports on first request, applies UI sampling (sRGB, bilinear, clamp, no mips,
   `TEXTUREGROUP_UI`), roots the texture and caches it by key. `FlushCache` exists for tests and
   live tuning. Calls are Game Thread only.
3. **Assets still win.** `FItemDefinition::IconPath` remains the first lookup. When the PNGs are
   migrated to imported `UTexture2D` assets for shipping, setting `icon` in `Items.json` switches
   a row without touching call sites.
4. **Stage the folder.** `+DirectoriesToAlwaysStageAsNonUFS=(Path="UI/Icons")` keeps the PNGs in
   cooked builds; `FPaths::ProjectContentDir()` resolves in editor, PIE and packaged runs.
5. **Deterministic post-process, not hand editing.** `Tools/process_ui_icons.py` performs the
   magenta chroma key, edge despill, content crop, premultiplied resize to 256×256, a per-material
   exposure lift for very dark icons (cable, coal, charcoal) and the contact sheet, so the set can
   be regenerated identically from the raw images.

## Alternatives Considered

- **Import every PNG as a UTexture2D asset now.** Better shipping compression and no runtime IO,
  but it needs an editor import step (`UAssetImportTask`) or a commandlet, creates 15 `.uasset`
  files that churn on every art iteration, and blocks the UI pass on editor automation. Revisit
  at the shipping gate; `IconPath` already supports it.
- **Procedural icons drawn in C++.** No external files and fully deterministic, but flat
  geometric output cannot match the hand-painted set and would have taken longer than generating
  the art. Rejected for visual quality.
- **One icon atlas.** Fewer draw states, but every art change would shift UVs and invalidate the
  stable per-key lookup. Rejected while the set is still growing; an atlas can be added later
  behind the same `GetIcon(Key)` API.
- **Keep block-texture proxies.** Rejected: it is the visual debt this work removes.

## Consequences

### Positive
- Designers can replace a PNG and see it on the next launch with no import or rebuild.
- One lookup path for items, blocks, recipe book, HUD and panels; block textures remain the
  fallback for natural blocks.
- The source art, the keying pipeline and the 256×256 outputs are all versioned.

### Negative
- Runtime import is uncompressed: 15 × 256² × 4 B ≈ 3.9 MB of texture memory, versus a compressed
  asset. Acceptable for the icon set; migrate to assets before shipping if memory matters.
- The first UI frame that requests an icon pays a PNG decode + upload; the cache makes it a
  one-time cost per key.
- Cooked builds depend on the NonUFS staging rule; forgetting it shows block proxies, not a crash.

## Validation Criteria
- `Lamplighter.UI.IconFiles` verifies all 15 PNGs exist, are valid PNGs and are 256×256.
- `Lamplighter.UI.IconTextures` verifies import, size, sRGB, UI group, caching and unknown keys.
- Standalone galleries (`-VoxelBenchIconGallery`, `-VoxelBenchIconGalleryBlocks`) show the icons in
  the inventory and the quick-slot HUD; evidence `ui-01f-icon-gallery-items.png` and
  `ui-01f-icon-gallery-blocks.png`.
- Suite **105/105** on 2026-12-13.

## Related Decisions
- ADR-0040 (item registry and stable item ids) — the key namespace this ADR builds on.
- ADR-0033 (inventory UI) — the panel that first displayed the proxy icons.
