# ADR-0041: LIGHT-02e uses EU accounting with generator-first priority and deterministic shedding

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/Power/PowerRules.h`
- `Source/Lamplighter/Private/Power/PowerRules.cpp`
- `Source/Lamplighter/Public/WorldGenerator.h`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/Tests/PowerTests.cpp`
- `production/evidence/light-02e-eu-shedding-2026-12-12.md`
- `Docs/architecture/adr-0031-light-power-v1.md`
- `design/gdd/light-and-power.md`

## Context

LIGHT-02a–d gave the game a generator, cable flood fill, batteries and persistence, but power
was still binary: a lamp was powered by a radius or cable test, and a battery always drained at a
flat 1 unit/s regardless of how many lamps it supplied. The phase-3 GDD requires EU accounting,
source priority and shedding so that circuits have a real budget and a blackout is readable.

The existing battery scalar is "seconds of one-lamp draw" and is saved in `World.dat` v4. The
system is a single global power tick (once per second), not an actor graph; the block-native
generator and cable flood fill stay.

## Decision

1. **1 EU = one standard lamp for one second.** `LampDrawEUPerSecond = 1`. The existing battery
   scalar is reinterpreted as EU 1:1, so save v4 remains valid without a schema change.
2. **Fixed budgets.** One active generator supplies `GeneratorOutputEUPerSecond = 5`; one battery
   holds `BatteryCapacityEU = 600`, charges at most `BatteryChargePerSecond = 5` and delivers at
   most `BatteryDischargeLimitEUPerSecond = 3`.
3. **Generator-first priority.** Lamps in the generator field or on the generator cable flood are
   allocated first, in deterministic voxel order, until the generator budget is exhausted.
4. **Batteries second.** Remaining lamps are allocated to charged batteries sorted by descending
   charge with voxel order as the tie-break; each battery's discharge is the number of lamps it
   actually supplies, capped by its limit and current charge.
5. **Deterministic shedding.** Lamps that the combined budget cannot cover are added to
   `ShedLamps`, removed from `PoweredLamps` and contribute zero gameplay and rendered light. The
   allocation order is voxel order, so the same world state always sheds the same lamps.
6. **Surplus charges only generator-reachable batteries**, split evenly and capped per battery.
   A battery may charge from the generator while its own local circuit supplies lamps the
   generator cannot reach.
7. **Pure rule helpers.** `AllocateLampSupply` exposes the shedding arithmetic; the world owns
   reachability and rate assignment. `TickBatteryCharge` accepts the allocated draw instead of a
   hardcoded flat rate.

## Alternatives Considered

- **Per-circuit actor graph.** Rejected for now: LIGHT-02b already provides the cable flood fill,
  and an actor graph would duplicate the block save/load and the light-source extraction. The
  allocation pass can later be moved to per-source components without changing the rules.
- **Drain batteries proportionally across all lamps.** Rejected: harder to explain and to test;
  "one battery runs three lamps" is the readable contract.
- **Shed the nearest lamps first.** Rejected: farthest/shed-in-voxel-order is deterministic and
  keeps the source-adjacent room lit, which matches the "safe room" player fantasy.
- **Migrate the save to a new EU field.** Rejected: the scalar is already one-lamp-seconds; a
  schema bump would add risk for no behavior change.

## Consequences

### Positive

- Circuits have a real budget; a battery blackout is legible and testable.
- Shedding is deterministic and covered by pure tests plus a focused standalone run.
- Save v4 stays compatible; no new persistence fields.
- The lamp/light query contract is unchanged; only membership in `PoweredLamps` changes.

### Negative / limits

- A single global allocation pass; no per-circuit meters or priority groups yet.
- Generators/batteries are still one active generator and a flat 3 EU/s per battery.
- The rates are constants, not DataTable rows; authored balance data is future work.
- Wireless battery radius still coexists with cables as a deliberate simplification.

## Migration Plan

- `BatteriesPoweringLamps` is replaced by `BatteryChargeRateEU` / `BatteryDischargeRateEU` and the
  `PoweredLamps`/`ShedLamps` sets. Any Blueprint/debug consumer should read those or the
  `Power report` log line.
- `TickBatteries(DeltaSeconds)` no longer takes a battery set; `RebuildPowerNetwork` computes the
  flow first.
- `DebugBuildPowerNetwork(ExtraLamps, InitialBatteryChargeEU)` and `-VoxelBenchPowerShed` cover
  the shedding path; `PurgePowerTestNetwork` scans the debug volume instead of fixed voxels.

## Validation Criteria

- `Lamplighter.Power.Rules`: 5 EU → 5 lamps, 3 EU → 3 lamps, 8 EU → 8 lamps, 3.5 EU → 3 lamps,
  0/negative → 0, allocated draw drains the exact EU amount.
- Standalone generator-on report: `loadEU=1.0 surplusEU=4.0`; offline: battery discharge 1 EU/s.
- Standalone shed report: 5 lamps on generator (`loadEU=5.0`), offline `poweredLamps=3
  shedLamps=2 dischargeEU=3.0`.
- Full suite green at **98/98**; purge after reload removes 0 blocks.

## Related Decisions

- ADR-0031 owns LIGHT-01's block-native generator/lamp and local field; this ADR adds the EU
  budget on top of it.
- LIGHT-02b/c own the cable flood fill and battery save; their contract is unchanged.
