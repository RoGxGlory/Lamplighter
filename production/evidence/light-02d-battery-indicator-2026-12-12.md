# LIGHT-02d — Battery charge indicator (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.

## What changed

- `AChunkActor::UpdateTorchLights` now handles Battery light sources: while
  `GetBatteryChargeAt(BatteryVoxel) > 0`, it acquires a pooled point light above the battery with
  a dim cyan halo (intensity 1800, radius 650 cm, colour 0.35/0.75/1.0).
- The light is re-evaluated by the existing `RefreshLightSources` path, which is marked dirty when
  a battery crosses 0 ↔ positive charge; the visible state therefore follows the backup state
  without a per-frame update.
- `Lamplighter.Light.SourceExtraction` now includes a battery and asserts its world position/id
  alongside torch/lamp extraction.
- The VoxelBench power test requests a `light-02d-battery` screenshot at frame 250 for future
  captures.

## Validation

- `Lamplighter.Light.SourceExtraction` passes with three sources (torch, lamp, battery).
- Full suite **98/98**.
- The attempted night capture was obstructed by a wall and is not used as visual proof; a clear
  PIE capture of the cyan battery halo remains a presentation task. The light path is the same
  pooled point-light path already validated for torches/lamps.

## Remaining

- EU accounting, source priority and circuit shedding (LIGHT-02d mechanics).
- Authored battery/cable meshes and a stronger charge readout (HUD or block tint).
