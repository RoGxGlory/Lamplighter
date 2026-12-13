# ADR-0049: Shared native UI kit for panels, buttons and controls

## Status
Accepted

## Date
2026-12-13

## References
- `Source/Lamplighter/Public/UI/UiKit.h`
- `Source/Lamplighter/Private/UI/UiKit.cpp`
- `Source/Lamplighter/Public/UI/LamplighterUIStyle.h`
- `Source/Lamplighter/Private/UI/IconLibrary.cpp`
- `Content/UI/Icons/ui_close.png`, `Content/UI/Icons/ui_craft.png`
- `Content/UI/Panels/panel_steel_slim.png`, `Content/UI/Panels/panel_steel_heavy.png`
- `Content/UI/Panels/button_steel.png`
- `Tools/process_ui_icons.py`, `Tools/process_ui_panels.py`
- `production/evidence/ui-01k-themed-ui-kit-2026-12-13.md`
- `production/evidence/ui-01l-panel-skins-2026-12-13.md`

## Context

The interactive panels were native `UUserWidget`s built from UMG primitives, but each one
owned its own flat `UBorder` panel, text-only `UButton` and default Slate controls. The result
was inconsistent:

- inventory, crafting, furnace, container, pause, settings and the main-menu new-world panel
  had different paddings, no common outer frame and no close affordance;
- settings used stock white combo boxes, white sliders, white scrollbars and stock check
  boxes, which broke the dark horror palette;
- the furnace cook bar and the container row actions had no themed style;
- the crafting/close actions had no authored glyphs, while the item/block icon pipeline
  (ADR-0045) already existed.

Doing this per widget would duplicate brushes and styles and drift again on the next panel.

## Decision

1. **One native kit.** `UI/UiKit` exposes `FramePanel`, `MakeButtonStyle`, `MakeTextButton`,
   `MakeCompactButton`, `MakeCloseButton`, `MakeGlyphButton`, `MakeBookGlyph`,
   `MakeFilterGlyph`, `MakeHeading` and themed style factories for sliders, check boxes, combo
   boxes, progress bars, scroll bars and editable text boxes. Panels call the kit instead of
   constructing one-off brushes.
2. **Authored textures only where they earn it.** `ui_close` and `ui_craft` are generated in
   the Gemini web app and processed by `Tools/process_ui_icons.py` into the existing
   `LamplighterIcons` pipeline. Book, filter and arrow glyphs stay native UMG geometry so they
   scale without new assets. Panel faces are authored 2048 px steel/sodium art processed by
   `Tools/process_ui_panels.py` into 512 px nine-slice skins; `UiKit::ApplyPanelSkin` sets a
   `DrawAs=Box` brush with normalized UV margins (`SlimMargin = 25/512`,
   `HeavyMargin = 30/512`) and falls back to a solid Surface brush when the PNG is missing.
   A 3:1 button plaque uses the same pipeline (`button_steel`, 512x170) for primary and compact
   actions, while repeated recipe rows and tabs keep the flat button style.
3. **Style, not state.** The kit only builds visuals and forwards clicks; gameplay state stays
   in the owning widget/controller. The existing delegates (`OnClosed`, `OnClicked`, settings
   callbacks) are unchanged.
4. **Bench-only capture hooks.** `DebugPauseMenu`/`DebugSettingsPanel` and
   `-VoxelBenchMenuShots` show the menu widgets without pausing the world so the screenshot
   bench keeps ticking. They are `Exec`/diagnostic hooks, not gameplay paths.

## Consequences

- Every panel now shares the same authored steel/sodium frame, surface fill and sodium accents;
  the slim skin is used for gameplay panels and the heavy skin for pause/settings heroes.
- Settings controls match the palette; the combo **popup list** still uses Slate defaults until
  a later pass.
- New panels should call `LamplighterUI::Make*` / `ApplyPanelSkin`; a new one-off panel style is a
  review finding.
- The two authored glyphs are 256 px PNGs loaded at runtime; the panel skins are 512 px PNGs
  and the button plaque is 512x170, loaded from `Content/UI/Panels` and staged as NonUFS.
  Missing files degrade to the old flat Surface panel rather than failing.
- The palette and outlines match the item/block icon set and the native UI tokens.

## Alternatives considered

- **Blueprint widget styles / a WBP theme.** Rejected: the panels are native C++ and the
  project is retiring legacy widget Blueprints (ADR-0048).
- **One large `UUserWidget` per panel with inline styling.** Rejected: duplicated brushes,
  inconsistent hover/press states and no single place to tune the theme.
- **Texture atlases for every glyph.** Rejected for now: only two glyphs need authored art;
  the rest are simple geometry that stays sharp at any DPI.

## Validation

- Build `LamplighterEditor` Win64 Development: Succeeded.
- `Automation RunTests Lamplighter`: 110/110 Success (new `Lamplighter.UI.PanelTextures`).
- Screenshots at 16:9 (1600x900), 21:9 (2560x1080) and 4:3 (1280x960); inventory, crafting,
  recipe book, furnace, container, pause, settings, main menu and new-world panel. Evidence:
  `production/evidence/ui-01k-themed-ui-kit-2026-12-13.md` and
  `production/evidence/ui-01l-panel-skins-2026-12-13.md`.
