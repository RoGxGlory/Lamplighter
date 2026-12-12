# LIGHT-02e — EU accounting, source priority and circuit shedding (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98** (`Lamplighter.Power.Rules` extended).

## Model

- Unit: **1 EU = one standard lamp for one second**.
- Lamp draw: `LampDrawEUPerSecond` = 1.
- Active generator output: `GeneratorOutputEUPerSecond` = 5.
- Battery: capacity 600 EU, charge rate ≤ 5 EU/s, discharge limit 3 EU/s.
- Source priority: generator first, then batteries (fullest first, voxel tie-break).
- Allocated lamps are processed in voxel order; lamps beyond the combined budget are **shed**
  (`ShedLamps`) and contribute no gameplay or rendered light.
- Generator surplus charges generator-reachable batteries evenly (capped per battery); a battery
  only drains the lamps actually allocated to it.
- The v4 battery scalar is unchanged (1 unit = 1 EU), so old saves stay readable.

## Standalone validation (`-VoxelBenchPowerTest`, focused, fixed pose 200,200,7898)

| Phase | Report |
| --- | --- |
| Generator on, 1 lamp | `generator=1 burn=80.0 outputEU=5.0 loadEU=1.0 surplusEU=4.0 poweredCables=2 networkLamps=1 poweredLamps=1 shedLamps=0 lamp=1 battery=1.9 chargeEU=4.0 dischargeEU=0.0` |
| Generator forced offline | `battery=6.0` then `battery=4.6 chargeEU=0.0 dischargeEU=1.0 poweredLamps=1 shedLamps=0` |
| Cleanup at frame 350 | `Power debug network removed; original blocks restored.` |

## Shedding run (`-VoxelBenchPowerShed`, 5 lamps, battery pre-charged 600 EU)

| Phase | Report |
| --- | --- |
| Generator on | `generator=1 outputEU=5.0 loadEU=5.0 surplusEU=0.0 poweredCables=2 networkLamps=5 poweredLamps=5 shedLamps=0 lamp=1 battery=600.0` |
| Generator forced offline | `poweredLamps=3 shedLamps=2 lamp=0 battery=598.8 chargeEU=0.0 dischargeEU=3.0` |

The battery covers its 3 EU/s limit; the two surplus lamps are shed. The original debug lamp is
the fifth in voxel order, so it is one of the two shed lamps (`lamp=0`), proving the light query
follows the allocation rather than the legacy radius field.

## Cleanup

- The bench restores the original blocks at frame 350.
- A follow-up purge run after reload reports `Power test network purge: removed 0 block(s)`.
- `DebugBuildPowerNetwork(ExtraLamps, InitialBatteryChargeEU)` records every placed block, so the
  shedding variant cannot leak into the saved world.

## Tests

- `Lamplighter.Power.Rules`: generator 5 EU/s → 5 lamps; one battery 3 EU/s → 3 lamps;
  combined 8 lamps; partial supply 3.5 EU → 3 powered; zero/negative supply → 0; allocated
  discharge drains at the circuit rate (2.5 EU/s × 2 s = 5 EU).
- Full suite **98/98**.
