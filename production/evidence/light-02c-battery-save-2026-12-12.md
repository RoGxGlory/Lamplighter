# LIGHT-02c — Battery persistence (save v4, 2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.

## What changed

- `FWorldSaveData` carries `TArray<FSavedBattery>` (voxel + charge seconds).
- `World.dat` is now **version 4**: after the POI section, `int32 BatteryCount` and
  `BatteryCount * (int32 X, Y, Z, float Charge)`.
- v1/v2/v3 saves remain readable; they simply have no battery section (empty state).
- `Sanitize` clamps each voxel to ±1,000,000, charge to `[0, 600]`, and caps the array at 4096.
- `AWorldGenerator::SaveWorldState` writes `BatteryCharges`; `LoadWorldState` restores them and
  clamps to capacity. A fresh world resets the map.
- Loaded charges are keyed by world voxel; `TickBatteries` prunes entries whose battery block is
  gone when the chunk is loaded, so a mined battery cannot leave an invisible source behind.

## Validation

- `Lamplighter.Save.WorldStateRoundTrip` now includes two batteries (one charged, one empty) and
  asserts voxel + charge round-trips.
- `Lamplighter.Save.QuickSlotItemID`, `CorruptFileFallsBack`, `LatestWorldSelection` still pass;
  suite **98/98**.
- Version 3 files without a battery section decode with an empty battery list.

## Remaining (LIGHT-02c)

- A visible battery charge indicator (block tint/light or HUD).
- EU accounting, source priority and circuit shedding.
- The PIE cable/battery soak (place generator → cables → lamp → battery; verify network lighting
  and drain) remains the acceptance step for LIGHT-02b/c.
