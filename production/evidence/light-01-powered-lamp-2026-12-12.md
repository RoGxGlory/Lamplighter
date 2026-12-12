# LIGHT-01 — Generator, fuel budget and powered lamp (2026-12-12)

**Verdict:** PASS for block placement, coal consumption, generator activation, lamp power,
light-level falloff and darkness return.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. Started PIE on a fresh save and called `GivePowerKit()` (1 generator, 2 lamps, 4 coal).
2. Placed a Generator at voxel `(3, 0, 78)`, an Electric Lamp at `(5, 0, 78)` and a Coal Ore
   block at `(3, 1, 78)` with `PlaceBlockAtVoxel`.
3. Before fuel: read generator state, lamp power and light level.
4. Waited one power tick; read active state, burn budget and light falloff.
5. Repeated the test with `GeneratorBurnSeconds = 4` to observe the burn-out.
6. Switched the day/night cycle to night and captured the lamp pool.

## Observed

| Check | Result |
|---|---|
| Placement | Generator, lamp and coal all `PlaceBlockResult.SUCCESS` |
| Generator registered | `(3, 0, 78)` |
| Before fuel | `active=false`, `lampPowered=false`, `light=0` |
| After coal | `active=true`, burn budget counting down from 30 s |
| Lamp powered | `lampPowered=true` |
| Light at lamp | 15 |
| Falloff | d1=14, d2=13, d3=12, d4=11, d5=10, d6=9, d7=8, d8=7, d9=0 |
| Burn-out (4 s budget) | coal block consumed (`blockId 0`), `active=false`, `burn=0`, `lampPowered=false`, `light=0` |
| Night capture | sodium pool above the lamp block; rest of the scene dark |

The generator consumes a Coal Ore block within its 3×3×3 neighbourhood. It does not consume
torches (torches remain infinite, per the canonical lighting GDD).

## Rules

- Generator and Electric Lamp are solid block IDs 28 and 29.
- One active generator v1; the last placed generator is the active one.
- Coal burns for `GeneratorBurnSeconds` (default 80 s); one coal block is consumed per burn.
- A lamp is powered when its voxel is within `PowerFieldRadius` (default 8) Chebyshev blocks of
  the active generator.
- Lamp contribution: `max(0, 15 - ChebyshevDistance)` within 8 blocks.
- `VoxelLightQuery::CalculateLightLevel` now includes `GetPowerLightAt`, so mob spawning and the
  Angel's `IsInDarkness` gate respect powered lamps as well as torches and sky.
- The render pool uses the same lamp voxels; the point light is lifted above the solid lamp block
  so the block cannot occlude its own pool.

## Limitations

- No cables, battery or circuit graph yet: LIGHT-01 v1 is a local power field. Cables/batteries/
  shedding are LIGHT-02 and the phase-3 grid GDD.
- The generator burn timer is transient; the consumed coal block persists in the chunk save, so a
  reload restarts the generator from the remaining coal.
- The kit is a console/Blueprint playtest aid (`mdw.Power.GiveKit`) until ITEM-01 gives the
  generator/lamp a crafting source.
- Block 28/29 have fallback textures and quick-slot names; authored art/data rows are future work.
- Full suite after this slice: **74/74**.

## Image

![Powered lamp at night](light-01-powered-lamp.png)
