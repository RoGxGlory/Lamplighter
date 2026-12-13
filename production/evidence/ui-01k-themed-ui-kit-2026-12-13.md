# UI-01k - Themed native UI kit (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **109/109**, 0 failures.

Evidence: `ui-01k-inventory-16x9.png`, `ui-01k-inventory-21x9.png`,
`ui-01k-inventory-4x3.png`, `ui-01k-crafting-panel.png`, `ui-01k-recipe-book.png`,
`ui-01k-furnace.png`, `ui-01k-container.png`, `ui-01k-pause-menu.png`,
`ui-01k-settings.png`, `ui-01k-main-menu.png`, `ui-01k-main-menu-hover.png`,
`ui-01k-new-world.png`.

## Problem

UI-01g/01h/01j made the HUD native, but the interactive panels still used flat
`UBorder` surfaces with text-only `UButton`s. Settings controls kept the default Slate look
(white combo boxes, white sliders, white scrollbars), and the furnace progress bar and the
container row actions were unstyled. The panel set had no close affordance and no authored
craft/recipe glyphs.

## Shared kit

`Source/Lamplighter/Public/UI/UiKit.h` / `Private/UI/UiKit.cpp` is now the single style source:

- `FramePanel` - 1 px raised outer frame around a Surface panel.
- `MakeButtonStyle` / `MakeTextButton` - themed button fill, 3 px sodium accent, optional
  authored 18 px icon.
- `MakeCompactButton` - list-row chip with an optional 12 px icon.
- `MakeCloseButton` - square rust-hover close button using the authored `ui_close` glyph.
- `MakeGlyphButton`, `MakeBookGlyph`, `MakeFilterGlyph` - native geometry glyphs.
- `MakeSliderStyle`, `MakeCheckBoxStyle`, `MakeComboBoxStyle`, `MakeProgressBarStyle`,
  `MakeScrollBarStyle`, `MakeTextBoxStyle` - dark controls with sodium highlights.

Authored glyphs are generated in the Gemini web app, then processed by
`Tools/process_ui_icons.py` (magenta key, despill, crop, 256 px):

- `Content/UI/Icons/ui_close.png` (raw: `Content/UI/Icons/Raw/ui_close.jpeg`)
- `Content/UI/Icons/ui_craft.png` (raw: `Content/UI/Icons/Raw/ui_craft.jpeg`)

All other glyphs (recipe book, filter, arrows) are native UMG geometry, so they stay crisp at
any resolution and follow the palette.

## Applied

| Surface | Changes |
| --- | --- |
| Inventory | framed panel, header close button, framed hand-craft output, compact `FABRIQUER` with hammer, themed recipe scrollbar and filter glyph |
| Crafting (`ETABLI`) | framed panel, header rule and close button, `FABRIQUER` with hammer, `FERMER` with close glyph, framed output slot, themed recipe list |
| Furnace | framed panel, furnace block icon, themed cook bar (6 px track, sodium fill), `RECUPERER`/`FERMER` themed |
| Container | framed panel, block icon, compact `PRENDRE` chips, themed `TOUT PRENDRE`/`FERMER` |
| Recipe book | native book glyph, filter glyph, themed scrollbar and row style |
| Pause | framed panel, sodium rule, accent buttons; removed unsupported Unicode glyphs |
| Settings | framed panel, sodium header rule, themed sliders/check boxes/combo boxes/text fields, themed tabs and back button |
| Main menu | sodium accent rails on the text entries (dim -> sodium on hover), framed new-world panel with sodium rule and themed text fields |
| HUD | unchanged; still the native hotbar, reticle and tooltip from UI-01g/h |

## Validation

- **Inventory 16:9** (`ui-01k-inventory-16x9.png`): frame, close button, hand-craft slot,
  hammer craft button, filter glyph and dark scrollbar; counts and state read correctly.
- **Inventory 21:9 / 4:3** (`ui-01k-inventory-21x9.png`, `ui-01k-inventory-4x3.png`): panel
  stays centred and fully readable; hotbar remains centred at the bottom.
- **Crafting** (`ui-01k-crafting-panel.png`): 3x3 grid, framed output, hammer `FABRIQUER`,
  close glyph in the header and footer, themed recipe list.
- **Recipe book** (`ui-01k-recipe-book.png`): filter glyph, row hover band, themed scrollbar.
- **Furnace** (`ui-01k-furnace.png`): block icon, framed panel, 6 px cook track; the fill is
  sodium when cooking (bench shows the empty state).
- **Container** (`ui-01k-container.png`): compact `PRENDRE` chips and themed footer actions.
- **Pause / Settings** (`ui-01k-pause-menu.png`, `ui-01k-settings.png`): no tofu glyphs;
  sliders show a dim track with sodium thumbs, toggles use a sodium square when on.
- **Main menu** (`ui-01k-main-menu.png`, `ui-01k-main-menu-hover.png`,
  `ui-01k-new-world.png`): accent rails stay dim at rest and turn sodium on hover; the new-world
  panel is framed with a sodium rule and dark text fields.
- **Automation**: `Automation RunTests Lamplighter` -> 109/109 Success.

## Caveats / follow-ups

- The combo-box **popup list** still uses Slate's default menu styling while open; only the
  closed field is themed. Theme it if the popup is exposed in a future screenshot review.
- The pause/settings captures use the bench hook `-VoxelBenchMenuShots` ->
  `DebugPauseMenu`/`DebugSettingsPanel`, which shows the widgets without pausing the world so
  the bench keeps ticking. The real pause flow (`Esc`) was not re-injected in this pass; the
  widgets and bindings are unchanged.
- The main-menu captures are real Win32 client-area grabs, not `FScreenshotRequest`, because the
  bench subsystem does not run on `Lvl_MainMenu`.
- A one-off startup log pair `WorldGenerator: Interacted with Crafting Table at (3, 2, 78)` was
  observed when the 21:9 bench spawned next to the saved table; it did not reproduce at 4:3.
  It is a gameplay/input path, not a UI style regression; record it for QA if it recurs.
