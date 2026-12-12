# UI-01b — quick-slot stack counts (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Evidence: `production/evidence/hud-item-1001-counts.png` (standalone, focused, 2560×1440).

## Problem

`WB_QuickSlots` ships `ImageItem1..9` and `ItemName` but no count text widget, so stacks were
invisible beyond their icon. Editing the Blueprint from C++ is not safe, and the previous
ITEM-02f change could only show the icon/name.

## Change

- New native `UQuickSlotCountOverlay`, a full-screen hit-test-invisible canvas above the
  Blueprint HUD (viewport Z 30).
- Every 0.2 s it resolves the active `WB_QuickSlots` widget and samples the cached geometry of
  `ImageItemN` (plus the known name variants). The count label is placed at the image's
  bottom-right with `×N`, Mono 11, bone text and a dark shadow.
- Counts are shown for stacks of 2+; single items and empty slots stay clean.
- DPI/viewport changes are handled by converting absolute geometry to the overlay's local space.
- If the HUD later gains its own count widget (`ItemCountN`/`CountN`/…), the overlay skips that
  slot automatically, so the UI-01 restyle can replace it without duplicate labels.
- Created by `AGameplayPlayerController`; no gameplay state and no Blueprint edit.

## Verification

`-VoxelBenchClearInventory -VoxelBenchGiveItem=1001:8 -VoxelBenchHudShot` (frame 120):

- slot 1 shows the Iron Ingot icon, the **Iron Ingot** label and **×8** at the icon's
  bottom-right;
- the other eight slots stay empty;
- the label remains legible over the night scene thanks to the shadow.

The crafting panel screenshots from CRAFT-01c also show **×4**, **×8** and **×3** counts on the
quick slots and inside the grid, confirming the overlay tracks inventory changes live.

Full suite: **101/101** (UI-only overlay; existing item tests unchanged).

## Limits

- The overlay reads the legacy HUD's image geometry; a UI-01 restyle that renames the icons will
  need the name list updated (or its own count widget, which the overlay detects).
- Counts are hidden for stacks of one, by design.
