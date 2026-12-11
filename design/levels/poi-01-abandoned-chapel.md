# POI-01 — Abandoned Chapel and Angel Nest (authoring brief)

| Field | Value |
|---|---|
| Status | Ready for POI-02 implementation (brief approved 2026-12-12) |
| Owner | game-designer / level-designer |
| Parent rules | `design/gdd/poi-placement.md`, `design/gdd/weeping-angels.md` |
| First implementation slice | `POI-02` (section-local index), then `SPWN-02` (nest tickets) |
| Footprint | 32 × 32 blocks (inside the 64 × 64 cap) |
| Nest | 2 Angels, persistent records, anchored away from the entrance |

## 1. Why this POI first

The chapel is the smallest authored place that still teaches the whole horror loop:

- it has a **landmark** (bell spire) readable at 150+ blocks;
- it is **dark by default** but can be made safe with a small number of torches;
- it contains a **finite Angel nest** the player can clear;
- it holds one authored piece of evidence and one useful reward, so the first POI is worth
  crossing the wilderness for.

It deliberately avoids the hospital's 6–12 Angels and the village's lighting simulation.
Those remain later content slices. The chapel is the tutorial for "light, watch, breach".

## 2. Placement

Use the standard region grid from `poi-placement.md` §3.2:

```text
RegionSize = 1024 blocks, Jitter = 192 blocks, MaxFootprint = 64 × 64
Candidate  = RegionCenter + Jitter(RegionHash)
Type       = Chapel when the biome table returns Chapel, otherwise None
```

Placement constraints (all must pass, otherwise the region is empty):

| # | Constraint | Value |
|---|---|---|
| C1 | Terrain height | `> SeaLevel + 1` |
| C2 | Corner slope over the 32 × 32 pad | `≤ 3` blocks |
| C3 | Pad depth | `PadZ − 8 ≥ 4` |
| C4 | Pad + spire height | `PadZ + 22 + 8 ≤ ChunkHeight` |
| C6 | Saved player chunks | Player edits win; do not stamp over a saved delta |

Pad: `PadZ = median(corner heights)`, `PadMargin = 2`, `FeatherWidth = 3`.
Subsoil: biome subsoil; surface: the biome's surface block.

Do **not** re-roll a failed candidate. The region stays empty, preserving determinism.

## 3. Blockout (32 × 32 × 22)

Local axes: `+X` = entrance direction, `+Z` = up. Pad origin is the south-west corner.

```text
z 21 ┌────────────── spire cap (lantern, unlit) ──────────────┐
z 18 │        bell chamber 7×7, open arches                 │
z 12 │   nave 20×12, pew rows, two side aisles              │
z  8 │   altar dais 7×5, cracked altar block                │
z  5 │   sacristy 8×6 (east), vestry 6×5 (west)             │
z  0 │   foundation / crypt access hatch (locked)           │
     └──────────────────────────────────────────────────────┘
       x 0        x 12        x 20        x 32
```

Materials: cracked stone brick (stone with `CaveTag`/metadata variants), dark oak planks,
cobblestone foundations, glass in the spire, iron bars on the crypt hatch.

### 3.1 Entrance module (Angel-free)

The first 8 blocks inside the doors are a **safe read**:

- two broken pew rows, a fallen hymn board, a cold candle stand;
- one unlit torch stub the player can light (the first teachable light action);
- no Angel anchor, no container, no ambush trigger in this module.

### 3.2 Nave and altar

- Nave: 20 × 12, ceiling at z 12, two rows of pews with a central aisle.
- Altar dais at the far end, one step up, cracked altar block.
- Behind the altar: a **false wall** (2 blocks thick) hiding the crypt stair.
- Evidence prop on the altar: `Journal_Chapel_01` (see §5).

### 3.3 Spire

- 7 × 7 bell chamber at z 18, open arches on four sides.
- Spire cap at z 21 with a lantern cage; the lantern is **unlit** by default.
- The spire is the landmark: it must be visible from 150 blocks in clear weather.
- Lighting the spire lantern is a deliberate risk/reward action: it makes the POI visible
  and safe above, but does not light the crypt.

### 3.4 Crypt and nest

- Crypt is 12 × 10 × 4 under the nave, reached by a stair behind the altar.
- Two **Angel anchors**:
  - `Nest_A`: behind the collapsed choir stalls, north-east corner, facing the stair.
  - `Nest_B`: inside the sealed reliquary alcove, west wall, only reachable after the
    first Angel is cleared or bypassed.
- The entrance module and the stair landing are **never** anchor points.
- Nest records are persistent (`bPersistent = true`), stored in the POI instance record.

## 4. Angel encounter flow

1. The player enters; the entrance is safe and readable.
2. The first torch teaches the light rule. In daylight the chapel is quiet.
3. At night (or inside the crypt), `Nest_A` wakes when the player is within 80 blocks.
4. The Angel stalks; looking at it freezes it; looking away lets it close or breach.
5. The false wall and the crypt stair give the Angel a **breach target** if the player
   hides behind them.
6. After `Nest_A` is cleared, `Nest_B` remains as the second, optional encounter.
7. Empty nests stay empty across save/load; they do not respawn.

## 5. Loot and evidence

| Prop | Location | Contents | Purpose |
|---|---|---|---|
| `Journal_Chapel_01` | Altar | 3-page note on the "choir that stopped" | Narrative, points to the crypt |
| `Reliquary` | Crypt alcove | 1 diamond, 2 gold blocks, 1 ancient torch | Risk/reward |
| `CandleCache` | Sacristy | 6 torches, 1 flint | Solves the light problem locally |
| `BellClapper` | Spire | Iron block + note | Optional landmark interaction |
| `CryptKey` | Vestry desk | Unlocks the crypt hatch from the entrance side | Alternate route |

All containers use the POI instance record (`FContainerState`), not world block metadata.
Loot tables are data-driven; these are the authored default rows for the first POI.

## 6. Save state

`FPOIInstance` (from `poi-placement.md` §3.9) for the chapel:

```cpp
RegionCoord        // stable key
Type = Chapel
PadOrigin          // world voxel of the pad corner
AngelNestRemaining // starts at 2, decrements on Angel death, never respawns
NpcCount = 0
bDiscovered        // set when the player enters the 24-block tell radius
bVillageLit = false
Containers         // reliquary, candle cache, vestry desk
```

The geometry is regenerated from the seed; only the record is saved. `LoadChunkDelta` runs
after stamping, so player edits always win.

## 7. Discovery tell

At 24 blocks, before the spire is obvious, the player gets one subtle cue:

- a slow, off-key bell sound every 20–40 s (audio slice), or
- dust falling from the bell arches (VFX slice), or
- a single unlit torch stub at the path entrance.

The tell is not a quest marker. It rewards walking slowly and looking up.

## 8. Acceptance criteria

- [ ] A region with `Type = Chapel` produces the same pad and blockout for the same seed,
      in any generation order.
- [ ] The entrance module contains no Angel anchor and no container.
- [ ] The spire silhouette is readable at 150 blocks in clear weather (screenshot).
- [ ] `Nest_A` wakes in darkness, freezes when observed, breaches a player-built wall, and
      kills on contact (AI-01 evidence applies).
- [ ] `Nest_A` and `Nest_B` deaths persist through save/load and do not respawn.
- [ ] The reliquary, candle cache, and vestry desk round-trip their contents.
- [ ] Player edits inside the footprint survive chunk regeneration.
- [ ] PIE screenshots: approach, entrance, altar, crypt stair, active breach.

## 9. Implementation order

1. `POI-02`: section-local POI index, `FPOIInstance`, deterministic chapel layout cache.
2. `SPWN-02`: nest tickets anchored at `Nest_A`/`Nest_B`, activation by chunk domain.
3. Content pass: blockout, props, journal text, lighting, audio/VFX tell.
4. Save hook: `FPOIInstance` in save v2 (after POI-02 lands).
5. PIE evidence and acceptance screenshots.

## 10. Out of scope for this POI

- Village lighting coverage and lamp theft.
- Hospital wards and lift shaft.
- NPC colonists and schedules.
- Multi-nest ecology beyond the two authored anchors.
