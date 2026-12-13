# UI-01l - Authored nine-slice panel skins (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **110/110**, 0 failures (new `Lamplighter.UI.PanelTextures`).

Evidence: `ui-01l-inventory-16x9.png`, `ui-01l-inventory-21x9.png`,
`ui-01l-inventory-4x3.png`, `ui-01l-crafting.png`, `ui-01l-furnace.png`,
`ui-01l-container.png`, `ui-01l-pause.png`, `ui-01l-settings.png`,
`ui-01l-new-world.png`, `ui-01l-panel-slim-9slice.png`,
`ui-01l-panel-heavy-9slice.png`.

## Why

UI-01k gave the panels a shared native frame, but the faces were still flat
`Surface` fills. The art direction asked for authored, scalable panel backgrounds: worn
industrial field-kit steel, a sodium-amber inlay and a quiet charcoal centre that keeps text
readable. The panels must stretch from a ~300 px furnace to a ~760 px inventory without visible
seams, so a nine-slice texture is the right format.

## Authored skins

Generated in the Gemini web app (Lamplighter UI Panel conversation), downloaded at 2048x2048,
cropped 2 px and resized to 512x512 by `Tools/process_ui_panels.py`:

| Raw | Runtime | Use |
| --- | --- | --- |
| `Content/UI/Panels/Raw/panel_steel_slim.jpeg` | `Content/UI/Panels/panel_steel_slim.png` | inventory, crafting, furnace, container, new-world panel |
| `Content/UI/Panels/Raw/panel_steel_heavy.jpeg` | `Content/UI/Panels/panel_steel_heavy.png` | pause and settings heroes |
| `Content/UI/Panels/Raw/button_steel_slim.jpeg` | `Content/UI/Panels/button_steel.png` | primary and compact action buttons |

Both panels are full-bleed edge-to-edge: blackened chipped steel frame, tiny corner rivets,
one continuous sodium-amber line and a nearly flat charcoal inner face. Edge decoration is
uniform along each side, so stretching only affects the centre. The button plaque is the same
language at 3:1, with a thinner edge so it stays legible at 30 px high.

Nine-slice margins are **normalized UV margins**, not pixels:
`SlimMargin = 25/512 = 0.0488`, `HeavyMargin = 30/512 = 0.0586`. Slate's box brush multiplies
the margin by the texture size; using 25 or 30 directly produced the "half panel" artifact
observed and fixed during this pass. The 9-slice preview contact sheets are checked in as
`ui-01l-panel-slim-9slice.png` / `ui-01l-panel-heavy-9slice.png`.

## Integration

- `UI/IconLibrary` now also loads `<Content>/UI/Panels/<key>.png` through the same rooted,
  sRGB/UI-group, bilinear/clamp transient texture cache as the item icons.
- `UI/UiKit` exposes `PanelSkin::Slim/Heavy`, `MakePanelBrush` and `ApplyPanelSkin`.
  `ApplyPanelSkin` sets a `DrawAs=Box` brush with the normalized margin and keeps the border's
  padding; a solid Surface brush remains as the fallback if a PNG is missing.
- `PlaqueButtonStyle` uses `button_steel` for `MakeTextButton` and `MakeCompactButton`.
  Recipe rows, tabs and the recipe filter deliberately keep the flat `MakeButtonStyle` so the
  repeated list stays quiet; the plaques are reserved for actions.
- `Config/DefaultGame.ini` stages `UI/Panels` as NonUFS alongside `UI/Icons`.
- The native 2 px sodium rails at the top of inventory/furnace/container and the internal
  sodium rules on settings/new-world were removed: the authored panel now owns the accent line.
- Paddings were adjusted for the frame width (crafting 34x30, furnace/container 36x32,
  inventory 36x30, pause/settings 56x54, new-world 56x46) so text never sits on the frame.

## Validation

- **Inventory 16:9** (`ui-01l-inventory-16x9.png`): frame, corner rivets, sodium line and
  charcoal face; the existing content, close button, craft button, filter glyph and scrollbar
  read exactly as before.
- **Inventory 21:9 / 4:3** (`ui-01l-inventory-21x9.png`, `ui-01l-inventory-4x3.png`): the
  nine-slice stays centred, square and readable at both extremes.
- **Crafting** (`ui-01l-crafting.png`): slim skin on the 3x3 table panel; no seams behind the
  recipe list, grid or output.
- **Furnace / container** (`ui-01l-furnace.png`, `ui-01l-container.png`): the same skin works at
  a much smaller auto-size; the cook bar and row chips remain legible.
- **Pause / settings** (`ui-01l-pause.png`, `ui-01l-settings.png`): heavy skin for the menus,
  steel plaque action buttons; sliders, toggles, combos and the back button are unchanged.
- **New world** (`ui-01l-new-world.png`): the menu modal now shares the same steel language.
- **Automation**: 110/110, including the new panel/button import, size and cache test.

## Caveats / follow-ups

- The panel texture's charcoal face carries very fine dust specks from the authored art. At
  1600x900 they read as subtle grime; at 21:9 they can look like tiny stars in the dark. Keep
  the current asset unless it distracts on a calibrated display.
- Recipe rows, tabs and the recipe filter stay flat on purpose: a plaque per repeated row was
  too busy. The plaques are reserved for action buttons.
- The heavy/slim split is deliberate (hero menus vs. gameplay panels). If a new panel is added,
  choose the skin by visual weight, not by widget type.
- Combo-box popup lists still use Slate defaults while open (same UI-01k caveat); the closed
  fields are themed.
