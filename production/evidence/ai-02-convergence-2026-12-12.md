# AI-02 v1 — Nightly convergence PIE validation (2026-12-12)

**Verdict:** PASS for the nightly transition, dark-floor placement, tag-based counting, and the
strength formula.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. PIE started at `TimeOfDay = 0.45` (day) on day 1. No convergence Angel existed.
2. `SetTimeOfDay(0.55)` switched the world to night.
3. Waited for the POI subsystem's 1 s timer.

## Observed

| Field | Value |
|---|---|
| `IsDay()` after the switch | false |
| `DayCount` | 1 |
| Convergence Angels | 1 (`BP_WeepingAngel_C_1`) |
| `NestId` | `Convergence` |
| Spawn location | `(67250, 31150, 7797)` — 67 / 31 blocks from the origin spawn, on a dark floor |
| Strength for day 1 | `clamp(1 + 1/3, 1, 6) = 1` |

The Angel is non-persistent, tagged separately from the chapel nest (`POI_0_0`), and is counted
by tag on later nights so a reload does not duplicate the wave.

## Rules covered by automation

`Lamplighter.AI.ConvergenceStrength`:
- night 0/2 → 1;
- night 3 → 2;
- night 6 → 3;
- night 15+ → 6 (cap).
- `GetConvergenceNestId() == "Convergence"`.

## Limitations

- V1 spawns around the player, not along a base-path corridor; the GDD's 250-block base path
  is `AI-02b`.
- The convergence Angel uses the existing stalk/breach component; no multi-nest ecology yet.
- The full suite after this slice is **68/68**.
