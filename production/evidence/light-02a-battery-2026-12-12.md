# LIGHT-02a — Battery backup (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.

## What changed

- New solid block **Battery (30)** with a provisional iron-casing texture (slice 8). It is a
  normal placeable block, uses the pickaxe, and is added by `GivePowerKit` / `mdw.Power.GiveKit`.
- Pure battery rules in `LamplighterPower`:
  - capacity **600 s**, charge **5 s/s** while inside an active generator field,
  - discharge **1 s/s** while the generator is offline and at least one lamp is within
    `BatteryPowerRadius = 8`,
  - charging wins over discharging; `TickBatteryCharge` clamps to `[0, capacity]`.
- `AWorldGenerator` tracks `BatteryCharges` (world voxel → seconds, not persisted yet):
  - batteries are discovered from the worker-extracted light-source list (no block scan);
  - `TickPower` charges from the active generator field and drains only as a backup when the
    generator is offline and a lamp is nearby;
  - stale entries are removed when a battery is mined/unloaded;
  - on/off transitions set `bPowerStateDirty` so lamp light pools refresh.
- `IsLampPoweredAt` is now generator **or** charged-battery powered; `GetPowerLightAt` no longer
  early-returns when the generator is offline, so battery-backed lamps emit light.
- `VoxelLightSources` extracts Battery alongside torches/lamps; `GivePowerKit` adds one battery.

## Behavior

- Place a battery within 8 blocks of the generator: it charges to full in 120 s.
- When the generator runs out of coal, the battery keeps nearby lamps powered for up to 600 s
  (one lamp draw), then the lamps go dark.
- A battery with no nearby lamp does not drain while the generator is offline.

## Validation

- `Lamplighter.Power.Rules` extended: charge rate, capacity clamp, discharge rate, zero floor,
  charging-wins rule. Full suite **98/98**.
- Battery discovery uses the same worker-extracted source list validated by
  `Lamplighter.Light.SourceExtraction`/`.CachedSourceQuery`.
- A dedicated PIE battery soak (place/charge/offline/drain) is the next validation step.

## Remaining

- **Cables** and a real power network (BFS/connected components) instead of the local cube field.
- Battery charge persistence in `World.dat` and a charge indicator (HUD/lamp colour).
- Authored battery mesh/texture; circuit shedding/EU accounting (LIGHT-02b/c).
