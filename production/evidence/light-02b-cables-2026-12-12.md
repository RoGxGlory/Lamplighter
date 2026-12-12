# LIGHT-02b — Cables and a real power network (2026-12-12)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **98/98**.

## What changed

- New solid block **Cable (31)** with a provisional metal casing texture; `GivePowerKit` /
  `mdw.Power.GiveKit` now adds 8 cables.
- Pure **`FloodPoweredCables`** rule: 6-neighbour flood fill from any source through cable
  blocks. Sources are the active generator voxel and every battery with charge > 0.
- `AWorldGenerator::RebuildPowerNetwork`:
  - collects cables, lamps and batteries from the worker-extracted light-source list;
  - floods the cables from the active generator + charged batteries;
  - marks every lamp adjacent (6-neighbour) to a powered cable as network-powered;
  - attributes each charged battery's cable network to its lamps so only supplying batteries
    drain.
- `IsLampPoweredAt` = network lamp OR local generator field OR local charged-battery field.
- `TickPower` rebuilds the network before and after `TickBatteries`:
  - before: determine which batteries supply network lamps;
  - after: reflect the new charges (a battery at 0 stops powering its lamps).
- A battery that is not charging drains while a local lamp (8-block field) **or** a cable-network
  lamp draws from it. A remote network drains even while the generator powers another area; a
  battery inside the active generator field only charges (charging wins).
- Cable/battery blocks are extracted by the worker light-source pass, so the network rebuild
  does not scan blocks voxel-by-voxel.

## Validation

- `Lamplighter.Power.Rules` extended: three connected cables power from a source, a disconnected
  cable stays dark, a second source powers the second segment; battery charge/discharge rules
  unchanged.
- Full suite **98/98**.
- **Standalone PIE/`-game` validation** (`-VoxelBenchPowerTest`, fixed pose, focused):
  - built generator (5,2,77) → cables (6,2,77)/(7,2,77) → lamp (8,2,77), battery (6,1,77),
    coal in the generator neighbourhood;
  - report with generator online: `poweredCables=2 networkLamps=1 lamp=1 battery=3.0`;
  - generator forced offline at frame 200 (coal removed):
    `poweredCables=2 networkLamps=1 lamp=1 battery=8.1`, then `battery=7.7` on the next report;
  - cleanup restored the captured blocks; no errors.
  The lamp stays lit from the **battery through the cables** after the generator is offline, and
  the battery drains while supplying it. The 62 ms hitch in the run is the debug block
  placement/remesh, not steady-state gameplay.

## Remaining (LIGHT-02c)

- Battery charge persistence and a visible charge indicator.
- EU accounting, circuit shedding and multiple source priorities.
- Authored cable/battery meshes/textures and cable visual connection states.
