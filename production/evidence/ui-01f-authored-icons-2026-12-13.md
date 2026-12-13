# UI-01f — Authored item and block icons (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **105/105**.
Evidence: `ui-01f-icon-gallery-items.png`, `ui-01f-icon-gallery-blocks.png`,
`ui-01f-icon-contact-sheet.png`.

## What changed

- **Art**: 15 icons generated in the Gemini web app from a fixed style brief (3/4 view,
  hand-painted semi-realistic voxel-survival, sodium rim light upper-left, cool fill lower-right,
  dark outline, flat `#FF00FF` background, no text/border/shadow/watermark):
  iron/gold ingot, iron/gold nugget, diamond, emerald, coal, charcoal, stick, crafting table,
  furnace, generator, electric lamp, battery, cable.
- **Source + pipeline**: raw JPEGs in `Content/UI/Icons/Raw`; `Tools/process_ui_icons.py`
  chroma-keys magenta, despills the edge, crops to the alpha bounds, fits every icon into the
  same 256×256 canvas with a premultiplied Lanczos resize, lifts the exposure of the darkest
  materials (cable ×1.35, coal/charcoal ×1.12) and writes the contact sheet.
- **Runtime library**: `Source/Lamplighter/Public/UI/IconLibrary.h` +
  `Private/UI/IconLibrary.cpp`. `GetIcon(Key)` imports `Content/UI/Icons/<key>.png` once with
  `FImageUtils::ImportFileAsTexture2D`, applies UI sampling (sRGB, bilinear, clamp, no mips,
  `TEXTUREGROUP_UI`), roots and caches the texture. Game Thread only; `FlushCache` for tests.
- **Lookup order**: `FItemRegistry::GetIcon` now tries the `icon` asset path, then the key PNG,
  then the block texture. `AChunkActor::GetBlockIconTexture` returns the authored icon for
  blocks 15 (crafting table), 16 (furnace), 28 (generator), 29 (electric lamp), 30 (battery) and
  31 (cable); natural blocks keep Patrix and the `/Game/Textures/Blocks` fallback.
- **Packaging**: `+DirectoriesToAlwaysStageAsNonUFS=(Path="UI/Icons")` in
  `Config/DefaultGame.ini`.
- **Tests**: `Lamplighter.UI.IconFiles` (15 keys, PNG signature, 256×256) and
  `Lamplighter.UI.IconTextures` (import, size, sRGB, UI group, caching, unknown key).
- **Bench**: `-VoxelBenchIconGallery` fills the nine slots with the item icons;
  `-VoxelBenchIconGalleryBlocks` fills them with the crafted/power blocks. Both open the
  inventory and capture at row 200. A 1 Hz warmup gate log and a 50-row progress log were added
  while diagnosing the run.

## Root cause found during validation

The bench stayed silent when launched without a map: `-game` opens `GameDefaultMap`
(`Lvl_MainMenu`), the bench subsystem resolves no `AWorldGenerator` and never leaves its warmup
gate. Passing the gameplay map fixes it. Use:

```
UnrealEditor.exe F:\Dev\MinecraftDeWish\Lamplighter.uproject
  /Game/FirstPerson/Lvl_FirstPersonTest -game -windowed -ResX=1600 -ResY=900
  -VoxelBench -VoxelBenchWarmup=3 -VoxelBenchIconGallery -VoxelBenchFrames=260
  -VoxelBenchQuit -NoSound
```

This is now the documented gallery command; the previous runs that appeared to "hang" were the
main menu rendering behind the loading screen, not a deadlock.

## Visual validation

`ui-01f-icon-gallery-items.png` (standalone, 1600×900, inventory open):

- nine authored item icons in the 3×3 inventory grid (iron ingot selected with the sodium ring,
  gold ingot, diamond, emerald, coal, charcoal, stick, iron nugget, gold nugget), each ×8;
- the same icons in the quick-slot HUD, counts aligned;
- the recipe book still resolves its output icons (Crafting Table row uses the new table art).

`ui-01f-icon-gallery-blocks.png`:

- crafting table, furnace, generator, electric lamp, battery and cable in the inventory and the
  HUD, plus iron ingot, diamond and coal as reference item icons;
- the cable was too dark at 48 px on the first pass; the ×1.35 exposure lift makes the coil read
  without changing its silhouette.

`ui-01f-icon-contact-sheet.png`: all 15 icons on the panel colour (`#171C21`) at 192 px, used to
judge outlines, rim light and consistent visual weight.

## Cleanup

The galleries leave nine stacks in the quick slots and `EndPlay` saves them. A follow-up
`-VoxelBench -VoxelBenchWarmup=2 -VoxelBenchClearInventory -VoxelBenchFrames=80 -VoxelBenchQuit`
run cleared the slots; `hud-items.png` then shows nine empty slots with the Glass target panel,
and no error lines were logged.

## Files

- `Source/Lamplighter/Public/UI/IconLibrary.h`
- `Source/Lamplighter/Private/UI/IconLibrary.cpp`
- `Source/Lamplighter/Private/Items/ItemRegistry.cpp`
- `Source/Lamplighter/Private/ChunkActor.cpp`
- `Source/Lamplighter/Public/VoxelBenchSubsystem.h`
- `Source/Lamplighter/Private/VoxelBenchSubsystem.cpp`
- `Source/Lamplighter/Private/Tests/IconLibraryTests.cpp`
- `Config/DefaultGame.ini`
- `Content/UI/Icons/*.png` (15 assets) and `Content/UI/Icons/Raw/*.jpeg` (sources)
- `Tools/process_ui_icons.py`
- `Docs/architecture/adr-0045-file-backed-ui-icons.md`
- `Docs/architecture/README.md`
- `Docs/SYSTEMS_REFERENCE.md` (section 38)

## Remaining

- Migrate the PNGs to imported `UTexture2D` assets (`icon` in `Items.json`) before shipping for
  compression; the runtime path stays as fallback.
- Authored tool icons, status/effect icons, HUD chrome, container/furnace header art.
- Recipe-book icon legibility audit at 1080p (the rows are ~16 px today).
