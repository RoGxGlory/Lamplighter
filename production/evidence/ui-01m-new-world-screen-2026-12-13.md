# UI-01m - New World creation screen (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **110/110**.

Evidence: `ui-01m-new-world.png`, `ui-01m-banner.png`.

## Why

The New World modal was a narrow 300 px column with two text fields and two flat text
buttons. It shared the steel skin after UI-01l but still read as a placeholder next to the
painted main menu. This pass turns it into a proper world-creation screen: a hero banner,
a clear information hierarchy, a live seed readout and steel plaque actions.

## Hero banner

Generated in the Gemini web app (Lamplighter UI Panel conversation), 3456x1152 (3:1):
a foggy voxel pine forest at dusk, a sodium lamp post on the dirt path, and the weeping Angel
silhouette on the horizon. Processed by `Tools/process_ui_panels.py` to
`Content/UI/Panels/world_creation_header.png` (1024x341) and loaded through
`LamplighterIcons::GetPanel`, so it stages with the rest of `UI/Panels` as NonUFS.

## Screen

- Panel widened to 680 px of content and moved to (150, 120); the slim steel panel skin from
  UI-01l frames the whole screen.
- 680x226 banner with a 1 px raised frame.
- Header row: `NOUVEAU MONDE / 01` kicker plus a `SURVIE` sodium chip.
- Display title `LE PREMIER SOIR`, pitch line `Une graine. Une lampe. La nuit tombe.`,
  1 px divider.
- Two-column form: world name and seed inputs on the left; a seed readout card on the right
  with the seed in 24 px sodium mono, a divider and a short explanation.
- `ALÉATOIRE` compact plaque generates a random seed and updates the field.
- `OnTextChanged` keeps the readout in sync; an empty field shows `ALÉATOIRE`.
- Actions: a 300 px `CRÉER LE MONDE` plaque and a `RETOUR` compact plaque. Both keep their
  existing `HandleCreateWorldClicked` / `HandleBackClicked` broadcasts; the widget still owns
  no gameplay state.
- The old main-menu flat text buttons are still used for the entry column, so the modal reads
  as a focused sub-screen rather than a second menu.

## Validation

- **New World 16:9** (`ui-01m-new-world.png`): banner, title, fields, live seed card and both
  actions are visible and fit without clipping. Captured from a real Win32 window.
- **Banner** (`ui-01m-banner.png`): 3:1 crop used at runtime.
- **Automation**: 110/110, including the banner size/import assertion in
  `Lamplighter.UI.PanelTextures`.
- The panel is fixed at 680 px content width and auto-height; at 1280x960 it still fits the
  left column (top 120, height ~620).

## Caveats / follow-ups

- `SURVIE` is a presentational chip for the only current mode, not an option. Add a real
  difficulty/mode control only when the gameplay descriptor supports it.
- The banner is static key art; it does not preview the actual seed. A generated preview would
  be a separate content pipeline.
- The seed readout shows the typed string; validation is still the existing `Atoi` + non-zero
  fallback on create. A non-numeric or empty field produces a random seed, as before.
