# Power-test network purge (2026-12-12)

The LIGHT-02b standalone validation placed a debug generator/cable/lamp/battery network near the
benchmark spawn at world voxels:

- generator (5,2,77), cables (6,2,77)/(7,2,77), lamp (8,2,77),
- battery (5,1,77) and (6,1,77) from the two test variants,
- coal (6,2,78).

`AWorldGenerator::PurgePowerTestNetwork` replaces only known debug block ids
(Generator/Cable/Electric_Lamp/Battery) with **Dirt**, removes Coal Ore, clears the battery/network
state and writes the chunk deltas through `SetBlockSilently`. Anything else at those coordinates is
left untouched.

## Result

- First maintenance run: `Power test network purge: removed 6 block(s)`.
- Second run after reload: `removed 0 block(s)` — the chunk deltas persisted, the network is gone.
- `mdw.Power.PurgeTestNetwork` is available for future cleanups; the one-shot bench flag is
  `-VoxelBenchPurgePower` (with `-VoxelBenchPurgePower`, the bench purges, saves and quits).
- Full suite **98/98**.

The solid positions now hold Dirt (ground-like) instead of the debug blocks; the coal position is
Air. No debug generator, cable, lamp or battery remains in the saved world.
