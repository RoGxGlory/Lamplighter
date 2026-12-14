# LAMPLIGHTER Kanban

**Status:** Active
**Last updated:** 2026-12-13
**Board owner:** Producer
**Work source:** `production/BACKLOG.md`
**Milestones:** `production/ROADMAP.md`
**Technical detail:** `Docs/architecture/minecraft-gap-register.md`

> One card = one backlog ID, or one explicit slice of an XL item (`VOX-01a`, `SAVE-01b`).
> XL items are split into sprint-sized slices so no card is "3+ weeks" on a 2-week board.
> The parent ID stays, and every remaining backlog ID appears below, split where needed.

---

## 1. Board Rules

### Columns

| Column | Meaning |
|---|---|
| **Backlog** | Accepted work that is not ready to start (dependency open, design question, or not in the current sprint). |
| **Ready** | Definition of Ready met; can start now. |
| **In Progress** | Actively being worked. WIP limit: **2** (1 feature + 1 infrastructure/verification). |
| **Verify** | Code done, waiting on build + full suite + PIE/screenshot evidence. |
| **Done** | Definition of Done met. Stays in the sprint's Done column until the sprint closes, then moves to §12. |

### Definition of Ready

- Backlog ID and one-line acceptance check exist.
- Dependencies are `Done`.
- No open design decision blocks the implementation.
- The touched systems and test strategy are known.

### Definition of Done

- Code builds (`LamplighterEditor`).
- Full automation suite green (currently **105/105**).
- New rule has a test; visual/gameplay change has PIE or screenshot evidence.
- Docs updated (`Docs/`, `design/gdd/`, or `production/`).
- No P0/P1 regression.

### Card format

`**ID** — title · size · estimated days · dependency · evidence required`

### Update ritual

- At sprint start: move Ready cards in, confirm the load, re-check dependencies.
- Daily: move cards, never exceed WIP 2.
- At sprint end: verify, archive Done, move unfinished cards to the next sprint or Backlog with a reason.
- At every milestone gate: review this board against `BACKLOG.md` and `ROADMAP.md`.

---

## 2. Capacity Model

| Item | Value |
|---|---|
| Sprint length | 2 weeks |
| Working days per sprint | 10 |
| Overhead (bugs, verification, docs, interruptions) | 20% |
| Effective implementation capacity | ~8 days per sprint |
| Size → estimate | S = 0.5 d, M = 3.5 d, L = 7.5 d, XL = split into L slices |
| Rule | At most **one L** per sprint. An M may pair with a gate task or a short slice, not with another L. |

This is a solo-developer plan. It does not assume parallel feature streams. Sprints are capacity
buckets, not promises; a slipped card moves to the next bucket instead of being compressed.

### Slice map (XL parents)

| Parent | Slices | Milestone |
|---|---|---|
| `VOX-01` | `01a`, `01b` | M3 |
| `VOX-03` | `03a`, `03b` | M3 |
| `VOX-04` | `04a`, `04b`, `04c` | M3 |
| `VOX-05` | `05a`, `05b` | M3 |
| `VOX-06` | `06a`, `06b`, `06c` | M3 |
| `AI-02` | `02a` (nest/convergence v1), `02b` (full ecology) | M1 / M3 |
| `AI-03` | `03a`, `03b` | M3 |
| `COMBAT-04` | `04a`, `04b` | M2 |
| `ITEM-01` | `01a`, `01b` | M2 |
| `ITEM-02` | `02a`, `02b` | M2 |
| `SAVE-01` | `01a`, `01b` | M1 |
| `PERF-01` | `01a` (baseline), `01b` (after async) | M1 / M3 |
| `POI-03` | `03a`, `03b` | M3 |
| `CAM-01` | `01a`, `01b` | M3 |
| `COLONY-01` | `01a`, `01b` | M3 |
| `CONTENT-02` | `02a`, `02b`, `02c` | M4 |
| `MULTI-01` | `01a`, `01b` | M5 |

`GATE-M1`, `GATE-M2`, `GATE-M3`, `GATE-M4`, `POLISH-01` and `RELEASE-GATE` are derived sprint
tasks, not backlog IDs.

---

## 3. Schedule Truth Check

The roadmap dates were written before the remaining work was itemised. Using the backlog's own
size estimates and the capacity model above, the remaining work does **not** fit the roadmap
dates:

| Milestone | Roadmap target | Capacity-based target | Delta | Why |
|---|---|---|---|---|
| M1 Playable Horror Slice | End Q1 2027 | **2027-05-21** (S11) | +1 quarter | ~81 person-days of M1 cards + overhead = 10–11 sprints. |
| M2 Systems Depth | End Q2 2027 | **2027-10-22** (S22) | +2 quarters | ~80.5 person-days after M1 = 11 sprints. |
| M3 World Scale | End Q3 2027 | **~2028-12** (M3-S29) | +5 quarters | ~211 person-days: async voxel, 192 height, colony, cameras, power. |
| M4 Content Alpha | End Q4 2027 | **~2029-05** (M4-S9) | +6 quarters | ~61 person-days: content, audio, localization, accessibility, balance. |
| M5 Beta / Release | 2028 | **~2029-08** (M5-S5) | +~1 year | Release, certification, store, multiplayer audit. |

**This is a capacity calculation, not a commitment.** The board uses the capacity-based schedule
as the working plan. `ROADMAP.md` keeps its published dates until the user approves a re-baseline.

**Ordering change.** The roadmap's Sprint 02–03 start the async voxel pipeline, but that pipeline
is M3 scope and about ten L slices. Starting it before M1 would push M1 into late 2027. This board
keeps M1 content first (S02–S11) and starts VOX in M3. This is part of the re-baseline decision,
not a silent change.

### If the release must be pulled back toward 2028

The cuts below save ~11 sprints (~5 months) and land M5 around **Q1 2029**:

| Cut | Sprints saved | Consequence |
|---|---|---|
| `COLONY-01a/b` (NPC schedules/jobs) | 2 | No colony in v1; phase-3 fantasy deferred. |
| `CAM-01a/b` (powered cameras/operator) | 2 | No delegated watching in v1; player must watch in person. |
| `MULTI-01a/b` (replication audit) | 2 | Single-player only at launch. |
| `VOX-06a/b/c` (192-block height) | 3 | Keep the current world height; 192 height post-launch. |
| `CONTENT-02c` + `AUDIO-02` polish | 2 | Smaller content/audio pass. |

To reach **end 2028**, add these cuts (about 6 more sprints):

| Cut | Sprints saved | Consequence |
|---|---|---|
| `AI-03a/b` (Brain activities/typed sensors) | 2 | Keep AI v1; perception does not scale with content. |
| `QA-04` (automated PIE runner) | 1 | PIE evidence stays manual. |
| `SAVE-03` (schema migrations) | 1 | One save schema at launch; no migration from alpha saves. |
| `CONTENT-02b` (second content pass) | 1 | Smaller content set. |
| `PERF-02` + `QA-05` (LODs/perf gate) | 1 | Fewer LODs; performance checked manually. |

The full-scope alternative is **~Q3 2029**. This is a product decision, not a scheduling trick.

---

## 4. Current Sprint — S01 (2026-12-09 → 2026-12-22)

**Goal:** close the M1 readiness debt and brief the first POI.
**Load:** 8.0 / 10 days. **WIP:** 2.

| Backlog | Ready | In Progress | Verify | Done |
|---|---|---|---|---|
| — | — | — | — | **AI-01** — Angel PIE validation: stalk, latch, contact, breach, dormancy · Done 2026-12-12 (evidence: `production/evidence/ai-01-angel-pie-2026-12-12.md`) |
| | | | | **CONTENT-01** — clean `BP_Mob_*` CDO stats · Done 2026-12-12 (`PostCDOCompiled` guard + folder compile; Skeleton MobType corrected) |
| | | | | **POI-01** — first POI + Angel nest brief · Done 2026-12-12 (`design/levels/poi-01-abandoned-chapel.md`) |
| | | | | **QA-03** — CI: build + automation suite · Done (`.github/workflows/build-ue.yml`) |
| | | | | **QA-01** — full suite **62/62** · Done 2026-12-12 |
| | | | | **ARCH-01/02/03** — paths, ADR index, roadmap/backlog · Done 2026-12-09 |
| | | | | **REL-01** — historical release banners · Done 2026-12-09 |
| | | | | **SKY-02** — new worlds start at noon · Done 2026-12-09 |
| | | | | **SAVE-01a/b** — world/player/time/weather/quick slots, atomic `World.dat`, corruption fallback, Continue · Done 2026-12-12 (POI state waits on POI-02) |
| | | | | **ENT-03** — section/chunk spatial index for records · Done 2026-12-12 (pulled forward from S02) |
| | | | | **CRAFT furnace v1** — Input/Fuel/Output slots, 8 s cook, carry-over burn, output-full pause · Done 2026-12-12 (grid/items/per-furnace state remain M2) |

**Next action:** start S02 with `POI-02` (section-local POI index) and `SPWN-02` (nest tickets),
then wire `FPOIInstance` into the v2 save. `PERF-01a` remains the S11 baseline card.

**S01 exit:** met — `AI-01`, `CONTENT-01`, `POI-01`, `QA-03` Done; suite green at 62/62.

### 4.2 Sprint - v0.5 audio, subtitles & accessibility (2026-12-14)

**Goal:** complete the feedback/accessibility slice and ship v0.5.0-alpha.

| Backlog | Done |
|---|---|
| **AUDIO-01** | Procedural cue table + `UGameplayAudioSubsystem`; material breaks/places, footsteps, pickups, mobs, Angel, player hurt, UI click; counters + 118/118; ADR-0052 |
| **AUDIO-02 v1** | Day/night/underground ambience beds, Angel stone-grind, mob vocals; music remains authored future |
| **UI-01i** | Crosshair fade after 3 s without an interactable/panels; native subtitles for mobs, Angel, pickups; light/fuel arc deferred (infinite torches) |
| **UI-03** | 19 inputs rebindable/persisted; live Slate scale 85–130 %; colourblind-safe damage/cue colours; subtitles toggle/size live |
| **REL-03** | v0.5.0-alpha notes + Windows Shipping package; GitHub release `0.5` |

**Next action:** v0.6 starts with `COMBAT-04` status effects and `LOOT-01` loot/XP tables, then
the manual 15-minute route and authored audio/SFX replacements.


### 4.1 Current Sprint - S02 (2026-12-12 - 2026-12-26)

**Goal:** first authored POI and its Angel nest, then convergence.

| Backlog | Ready | In Progress | Verify | Done |
|---|---|---|---|---|
| - | **SAVE-02** - async snapshot encode + atomic replace - L | - | - | **AI-02** - chapel nest + nightly convergence v1 - Done 2026-12-12 |
| | | | | **COMBAT-03** - typed damage context (ADR-0028) - Done 2026-12-12 |
| | | | | **UI-01a** - damage vignette + death screen - Done 2026-12-12 |
| | | | | **COMBAT-05** - one death pipeline (ADR-0029) - Done 2026-12-12 |
| | | | | **COMBAT-06** - camera/hit cue/VFX/SFX layer (ADR-0030) - Done 2026-12-12 |
| | | | | **LIGHT-01** - generator, coal fuel, powered lamp (ADR-0031) - Done 2026-12-12 |
| | | | | **VOX-02** - edit-safe heightmaps + spawn scan - Done 2026-12-12 |
| | | | | **LOOT-02** - chapel container one-time loot (ADR-0032) - Done 2026-12-12 |
| | | | | **UI-02a** - live inventory + Angel threat rim (ADR-0033) - Done 2026-12-12 |
| | | | | **VOX-03a** - immutable chunk snapshots + stale rejection - Done 2026-12-12 |
| | | | | **VOX-03b** - pure snapshot mesher + async publication (opt-in) - Done 2026-12-12 |
| | | | | **VOX-03b-perf** - streaming remesh budget, cached lookups, async cook; async mesh default on - Done 2026-12-12 |
| | | | | **SPWN-03** - spawn gate, real loading screen, chunk audit, fall rescue and safe respawn - Done 2026-12-12 |
| | | | | **SPWN-04** - Phase A correctness: PIE loading gate, StateTree removal, mob placement/controllers, mesh audit, degenerate triangles - Done 2026-12-12 |
| | | | | **PERF-03** - height-bounded chunk generation/mesh/light scans - Done 2026-12-12 |
| | | | | **PERF-04** - standalone runtime benchmark (GT/RT/GPU/draws, auto-run) - Done 2026-12-12 |
| | | | | **PERF-05** - static chunk mobility - Rejected 2026-12-12 (RT 11.3 vs 7.6 ms) |
| | | | | **PERF-06** - Quality/Performance presets + TSR upscaling in the settings screen - Done 2026-12-12 |
| | | | | **PERF-07** - DLSS 4.5 + FSR 4.1.2 upscalers, optional plugins, FSR 5.8.2 patch - Done 2026-12-12 (clean 1440p: 88/125/142 FPS) |
| | | | | **PERF-08** - 1440p native pass budget + resolution-aware default (Performance ≥1440p) - Done 2026-12-12 |
| | | | | **PERF-09** - Native TAA upscaler option (9.85 vs 11.33 ms at 1440p) - Done 2026-12-12 |
| | | | | **PERF-10** - DLSS Frame Generation implemented/tested, off by default (143 Hz cap) - Done 2026-12-12 |
| | | | | **POI-02** - region-grid chapel, deterministic layout, chunk index - Done 2026-12-12 |
| | | | | **SPWN-02** - chapel nest tickets, persistent `NestId`, save/load - Done 2026-12-12 |
| | | | | **SAVE-01** - POI section added; full v2 world/chunks/records/player/POI - Done 2026-12-12 |
| | | | | **QA-01** - full suite **79/79** - Done 2026-12-12 |

**Next action:** VOX-04 worker generation, cancellation and VoxelBench. Evidence:
`production/evidence/poi-02-spwn-02-pie-2026-12-12.md`,
`production/evidence/ai-02-convergence-2026-12-12.md`,
`production/evidence/combat-05-death-pipeline-2026-12-12.md`,
`production/evidence/combat-06-cues-2026-12-12.md`,
`production/evidence/light-01-powered-lamp-2026-12-12.md`,
`production/evidence/vox-02-heightmap-2026-12-12.md`,
`production/evidence/loot-01-container-2026-12-12.md`,
`production/evidence/ui-02-inventory-2026-12-12.md`,
production/evidence/vox-03a-snapshots-2026-12-12.md,
`production/evidence/vox-03b-async-mesh-2026-12-12.md`,
`production/evidence/vox-03b-streaming-perf-2026-12-12.md`,
`production/evidence/spawn-loading-safety-2026-12-12.md`,
`production/evidence/phase-a-correctness-2026-12-12.md`,
`production/evidence/height-bounded-chunks-2026-12-12.md` and
`production/evidence/ui-01-combat-feedback-2026-12-12.md`.

---

## 5. M1 Sprint Plan (S01–S11)

M1 gate: **2027-05-21**. All cards below are in addition to the S01 board.

| Sprint | ID | Card | Size | Days | Depends | Done when |
|---|---|---|---|---|---|---|
| S01 | AI-01 | Angel PIE validation (stalk, latch, contact, breach, dormancy) | M | 3.5 | — | Log + screenshots for all five behaviors; deterministic rule test added. |
| S01 | CONTENT-01 | Clean `BP_Mob_*` CDO `MobDefinition` | S | 0.5 | — | CDOs match runtime defaults; SpawnConditions + SoftDespawn pass. |
| S01 | POI-01 | First POI + Angel nest authoring brief | S | 0.5 | AI-01 | Brief covers blockout, evidence/loot props, nest placement, save state, acceptance shots. |
| S01 | QA-03 | CI: build + automation suite | M | 3.5 | — | CI builds the editor target, runs `Automation RunTests Lamplighter`, fails the merge on red. |
| S02 | ENT-03 | Section/chunk spatial index for records | L | 7.5 | ENT-01 (Done) | Records query by chunk/section; activation uses the index; save/load and soft despawn pass. |
| S03 | POI-02 | Section-local POI index | L | 7.5 | POI-01 | POI query by section; first POI registered; deterministic placement test. |
| S04 | SPWN-02 | POI/nest spawn tickets and activation | L | 7.5 | POI-02, ENT-03 | Nest activity is driven by its POI ticket; per-pass activation budget respected. |
| S05 | AI-02a | Angel nest + convergence v1 | L | 7.5 | POI-02, SPWN-02 | Nest dormant/active through records; basic night convergence PIE-verified. |
| S06 | LIGHT-01 | Torch/fuel budget + first generator/powered light | L | 7.5 | — | Fuel drains, generator powers one light, darkness still gates the Angel; resource sink documented. |
| S07 | COMBAT-03 | Typed damage context/tags | L | 7.5 | COMBAT-01 (Done) | Damage carries category, instigator, source; armor/immunity per category tested. |
| S08 | COMBAT-05 | One death pipeline + death screen | M | 3.5 | COMBAT-03 | Player/mob death share one pipeline; loot/XP only on death; screen and respawn feedback. |
| S08 | COMBAT-06 | Gameplay cues/hit VFX/SFX/camera feedback | M | 3.5 | — | Hit cue, damage vignette, knockback feedback; no gameplay state in UI. |
| S09 | SAVE-01a | Save v2: world/player/POI/records | L | 7.5 | ENT-03, POI-02 | Versioned header; player transform/vitals, records and POI state round-trip. |
| S10 | SAVE-01b | Save v2: chunks + corruption fallback + Continue | L | 7.5 | SAVE-01a | Continue restores the same world; corrupt file falls back safely; migration note. |
| S11 | PERF-01a | Fixed-route baseline benchmark | S | 0.5 | — | CSV baseline on a fixed route; p95/p99 recorded. |
| S11 | UI-01 | HUD restyle + damage vignette/death screen | M | 3.5 | COMBAT-05 | **Done**: native hotbar + D10 bar removal (UI-01g), native reticle/block tooltip (UI-01h), legacy WB_HUD/WB_QuickSlots deleted + C++ placement (UI-01j), authored icons (UI-01f), themed native UI kit (UI-01k), stack counts, drag/split, held stack, click-to-select, recipe book, 21:9/4:3 checks. Follow-ups: UI-01i (crosshair fade, light/fuel arc, subtitles). |
| S11 | GATE-M1 | 15-minute playthrough + bugfix buffer | — | 2.0 | all M1 | Automated 15-min soak done 2026-12-12 (p95 9.99/p99 11.02, save/continue OK); manual explore/encounter/loot route remains. |

**M1 load:** ~81 person-days, spread over 11 sprints (20–25% buffer included).

---

## 6. M2 Sprint Plan (S12–S22)

M2 gate: **2027-10-22**. Goal: replace block proxies and make the economy legible.

| Sprint | ID | Card | Size | Days | Depends | Done when |
|---|---|---|---|---|---|---|
| S12 | ITEM-01a | Item registry + definitions | L | 7.5 | — | **Done 2026-12-12** (ADR-0040): JSON registry, item-id quick slots, save v3, 95/95. |
| S13 | ITEM-01b | Stacks + components | L | 7.5 | ITEM-01a | Split/merge, components, conservation property tests. |
| S14 | ITEM-02a | Authoritative player inventory | L | 7.5 | ITEM-01b | Slot transactions, no UI-owned state, read model exposed. |
| S15 | ITEM-02b | Containers | L | 7.5 | ITEM-02a | Container records, open/close, validated transfers, save hooks. |
| S16 | CRAFT-01 | Data-driven recipe registry/cache | L | 7.5 | ITEM-01a | 01a–01i done 2026-12-13: registry, matching, 3×3/2×2 panels, drag/drop, split, shared book, power recipes, place-table loop; 103/103. |
| S17 | LOOT-01 | Loot tables + XP pipeline | L | 7.5 | ITEM-01a, COMBAT-03 | Context (killer/tool/explosion); death vs despawn; XP orbs. |
| S18 | COMBAT-04a | Status effect framework | L | 7.5 | COMBAT-03 | Duration/amplifier, apply/remove, GAS tags, tests. |
| S19 | COMBAT-04b | Immunity, stacking, persistence | L | 7.5 | COMBAT-04a | Immunity rules, stacking, save round-trip. |
| S20 | SAVE-02 | Async snapshot encode + atomic replacement | L | 7.5 | SAVE-01b | Worker encode, atomic replace, corruption test. |
| S21 | UI-02 | Inventory/crafting UI on view models | L | 7.5 | ITEM-02b | View models, no UI state, 16:9/21:9/4:3 verified. |
| S22 | CRAFT-02 | Per-furnace persistent state | M | 3.5 | CRAFT-01 | Done 2026-12-13: per-voxel furnace map, independent cooking, break drops, World.dat v7 with v6 migration; 102/102. |
| S22 | GATE-M2 | Systems gate | — | 2.0 | all M2 | Conservation, crafting, loot, effect and save round-trips pass; no P0/P1. |

**M2 load:** ~80.5 person-days, 11 sprints.

---

## 7. M3 Sprint Plan (M3-S1 → M3-S29)

M3 gate: **~2028-12**. Goal: async voxel pipeline, 192 height, POI scale, colony, cameras, power.
Dates are sprint buckets, not calendar promises.

| Sprint | ID | Card | Size | Days | Depends | Done when |
|---|---|---|---|---|---|---|
| M3-S1 | VOX-01a | Paletted storage types | L | 7.5 | — | Direct/paletted/packed representations; round-trip tests. |
| M3-S2 | VOX-01b | Packed words + memory benchmark | L | 7.5 | VOX-01a | Packed format, stable IDs, memory benchmark recorded. |
| M3-S3 | VOX-02 | Heightmaps for spawn/light queries | L | 7.5 | — | Heightmaps match column scans on generated and edited chunks. |
| M3-S4 | VOX-03a | Immutable chunk snapshots | L | 7.5 | VOX-01b | Snapshot types; no UObject pointers cross the worker boundary. |
| M3-S5 | VOX-03b | Revision publication + cancellation | L | 7.5 | VOX-03a | Stale results rejected; atomic Game Thread publication; cancellation tested. |
| M3-S6 | VOX-04a | Worker chunk generation | L | 7.5 | VOX-03b | **Done 2026-12-12** (ADR-0037): async default, nearest-first, mesh coalescing, 86/86. |
| M3-S7 | VOX-04b | Worker light | L | 7.5 | VOX-04a | Light on workers; incremental hooks; boundary tests. |
| M3-S8 | VOX-04c | Worker meshing/collision | L | 7.5 | VOX-04b | Meshing/collision on workers; chunk seam tests. |
| M3-S9 | VOX-05a | Incremental sky light | L | 7.5 | VOX-03b | Propagation/removal across chunk boundaries. |
| M3-S10 | VOX-05b | Block light + scheduled ticks | L | 7.5 | VOX-05a | Block light, scheduled ticks, save parity. |
| M3-S11 | VOX-06a | 192-height storage/heightmap migration | L | 7.5 | VOX-04c | Storage and heightmaps migrated; save migration note. |
| M3-S12 | VOX-06b | Worldgen + lighting at 192 | L | 7.5 | VOX-06a | Generation and lighting correct at 192; boundary tests. |
| M3-S13 | VOX-06c | Render distance/LOD verification | L | 7.5 | VOX-06b | Agreed p95/p99 at target render distance; LOD evidence. |
| M3-S14 | NAV-01 | Async A* over snapshots + path cache | L | 7.5 | VOX-03b | Paths use snapshots; cache invalidation tested. |
| M3-S15 | AI-02b | Full Angel nests + convergence | L | 7.5 | AI-02a | Multi-nest ecology, convergence, dormancy, PIE evidence. |
| M3-S16 | AI-04 | Multi-observer / last-seen Angel behavior | L | 7.5 | AI-02b | Two observers and last-seen memory tested. |
| M3-S17 | AI-03a | Brain activities | L | 7.5 | AI-02b | Activities drive goals without per-tick polling. |
| M3-S18 | AI-03b | Typed sensors | L | 7.5 | AI-03a | Staggered typed sensors; perception budget respected. |
| M3-S19 | POI-03a | Structure pools | L | 7.5 | POI-02 | Pool definitions load and validate. |
| M3-S20 | POI-03b | Deterministic structure placement | L | 7.5 | POI-03a | Same seed → same POIs; no overlap; boundary tests. |
| M3-S21 | CAM-01a | Powered camera actor + observation | L | 7.5 | LIGHT-01 | Camera observes the Angel and feeds the observation latch. |
| M3-S22 | CAM-01b | Camera operator + power dependency | L | 7.5 | CAM-01a, LIGHT-01 | Operator staffing; power loss disables observation. |
| M3-S23 | LIGHT-02 | Power shedding/generator/battery loop | L | 7.5 | LIGHT-01 | **02a–02e done 2026-12-12** (EU accounting/shedding); multi-circuit soak remains. |
| M3-S24 | COLONY-01a | NPC records + schedules | L | 7.5 | POI-03b | NPC records, daily schedules, save/load. |
| M3-S25 | COLONY-01b | Jobs + recruitment | L | 7.5 | COLONY-01a | Jobs, recruitment, persistence, no duplicate labour. |
| M3-S26 | QA-04 | Automated PIE scenario runner | L | 7.5 | — | Scripted explore/encounter/save scenario runs unattended. |
| M3-S27 | TECH-01 | Replace `LogTemp` in touched production files | M | 3.5 | — | Touched files use `LogLamplighter`; no new `LogTemp`. |
| M3-S27 | QA-05 | Performance regression gate in CI | M | 3.5 | QA-03, PERF-01a | CI fails on the agreed p95/p99 regression. |
| M3-S28 | PERF-01b | Before/after async benchmark | M | 3.5 | VOX-04c | Fixed-route comparison recorded; no regression. |
| M3-S28 | PERF-02 | Mob LODs + dithered fade | M | 3.5 | — | 3 LODs on `SK_Mob_Base`; visible transition verified. |
| M3-S29 | GATE-M3 | World-scale gate + bugfix buffer | — | 2.0 | all M3 | No sync gen/remesh on the GT; stale results rejected; 192-height budget met; 20+ mobs + nests within budget. |

**M3 load:** ~211 person-days, 29 sprints.

---

## 8. M4 Sprint Plan (M4-S1 → M4-S9)

M4 gate: **~2029-05**. Goal: content-complete alpha.

| Sprint | ID | Card | Size | Days | Depends | Done when |
|---|---|---|---|---|---|---|
| M4-S1 | AUDIO-01 | Audio direction + first SFX palette | M | 3.5 | — | Audio GDD reviewed; first palette implemented and mixed. |
| M4-S1 | UI-03 | Accessibility: remap, text scale, colorblind | M | 3.5 | UI-01 | Minimums verified on all target resolutions. |
| M4-S2 | AUDIO-02 | Ambience, Angel cues, music | L | 7.5 | AUDIO-01 | Ambience layers, Angel cues, music hook, mix pass. |
| M4-S3 | SAVE-03 | Schema migrations + corruption recovery | L | 7.5 | SAVE-02 | Old saves migrate; corrupt save recovers safely. |
| M4-S4 | CONTENT-03 | Angel Source boss objective | L | 7.5 | AI-02b | Source objective implemented and playable. |
| M4-S5 | CONTENT-02a | Biome content pass A | L | 7.5 | POI-03b | Planned biome set A authored and placed. |
| M4-S6 | CONTENT-02b | Biome/POI content pass B | L | 7.5 | CONTENT-02a | Planned biome/POI set B authored and placed. |
| M4-S7 | CONTENT-02c | Content polish pass | L | 7.5 | CONTENT-02b | Art/lighting/audio polish on the full content set. |
| M4-S8 | POLISH-01 | Balance/localization/accessibility pass (derived) | M | 3.5 | UI-03, LOCAL-01 | Balance numbers cited; strings localized; accessibility verified. |
| M4-S8 | LOCAL-01 | String tables + localization pass | M | 3.5 | UI-02 | All player-facing text in string tables; locale smoke test. |
| M4-S9 | GATE-M4 | Alpha gate + playtest report | — | 2.0 | all M4 | Feature-complete; no P0; known issues documented; go/no-go report. |

**M4 load:** ~61 person-days, 9 sprints.

---

## 9. M5 Sprint Plan (M5-S1 → M5-S5)

M5 gate: **~2029-08**. Goal: beta, certification, launch.

| Sprint | ID | Card | Size | Days | Depends | Done when |
|---|---|---|---|---|---|---|
| M5-S1 | RELEASE-01 | Release checklist + certification | L | 7.5 | M4 | Checklist passes; platform requirements mapped. |
| M5-S2 | RELEASE-02 | Store page, build pipeline, launch checklist | L | 7.5 | RELEASE-01 | Store metadata, signed build, launch checklist. |
| M5-S3 | MULTI-01a | Replication audit | L | 7.5 | — | Authority/ownership audit; no client-authoritative state. |
| M5-S4 | MULTI-01b | GAS prediction fixes | L | 7.5 | MULTI-01a | Predicted abilities verified under latency/loss. |
| M5-S5 | RELEASE-GATE | Certification + launch buffer | — | 5.0 | all M5 | Certification passed; launch checklist signed; rollback plan. |

**M5 load:** ~35 person-days, 5 sprints.

---

## 10. Milestone Gates

| Gate | Sprint | Pass condition |
|---|---|---|
| **M1** | S11 (2027-05-21) | 15-minute loop from a fresh save: explore → encounter → hide/fight → loot → save → quit → continue; Angel contact/breach/observation PIE-verified; full suite green; no P0/P1. |
| **M2** | S22 (2027-10-22) | Item conservation, crafting/furnace determinism, loot context, status effects, save round-trip; no block proxies in loot. |
| **M3** | M3-S29 (~2028-12) | No synchronous generation/remesh on the Game Thread; stale worker results rejected; 192-height and render-distance budget met; 20+ mobs + nests within budget. |
| **M4** | M4-S9 (~2029-05) | Feature-complete against the approved GDD; no P0; localization/accessibility minimums; alpha playtest report. |
| **M5** | M5-S5 (~2029-08) | `/release-checklist` and `/launch-checklist` pass; certification; rollback plan. |

---

## 11. Blocked / Decisions Required

| # | Decision | Blocks | Owner | Needed by |
|---|---|---|---|---|
| 1 | Approve the capacity re-baseline and the M1-first order (VOX moves to M3) | All milestone dates, Sprint 02–03 | Producer / user | S01 close |
| 2 | Confirm the first POI type and its nest layout | POI-01 → POI-02 → AI-02a | Game Designer / Level Designer | S01 |
| 3 | Confirm 192-block height and target render distance | VOX-06, PERF-01b | Technical Director | M3-S1 |
| 4 | Confirm COLONY and CAM remain in launch scope | COLONY-01, CAM-01 | Creative Director / user | M3-S1 |
| 5 | Confirm multiplayer is post-launch | MULTI-01 | Technical Director / user | M5-S1 |
| 6 | Decide whether the EngineWire PIE runner ships or stays a dev tool | QA-04 | Technical Director | M3-S26 |

**Stale backlog notes corrected here:** `audio-system.md` exists (Draft 2026-11-11), so
`AUDIO-01` is not blocked by a missing GDD; the QA epic is at **52 tests**, still no CI.

---

## 12. Done Log (Reference)

M0 and the current sprint, so the board does not re-open them:

- ARCH-01/02/03 — paths to `F:`, ADR index 0001–0026, roadmap and backlog.
- QA-01 — full suite **79/79** (2026-12-12).
- QA-02 — PIE combat/spawn/movement/grounding/respawn smoke.
- AI-01 — Angel stalk/latch/contact/breach/dormancy PIE evidence (2026-12-12).
- CONTENT-01 — `BP_Mob_*` CDOs re-synced and saved (2026-12-12).
- POI-01 — abandoned-chapel brief (2026-12-12).
- SAVE-01a/b — world/player/time/weather/quick slots, atomic `World.dat`, Continue (2026-12-12).
- ENT-03 — record chunk spatial index (2026-12-12).
- CRAFT furnace v1 — slots, 8 s cook, carry-over burn, output pause (2026-12-12).
- POI-02 — region-grid chapel layout, chunk index, `FPOIInstance` (2026-12-12).
- SPWN-02 — two-Angel chapel nest, persistent `NestId`, death accounting (2026-12-12).
- SAVE-01 — POI section in `World.dat` v2; record v2 `NestId`/`POIRegion` (2026-12-12).
- AI-02 — nightly convergence v1 (1 + DayCount/3, cap 6), tagged and counted across reloads (2026-12-12).
- COMBAT-03 — typed damage context, armor table, non-lethal poison, typed call sites (2026-12-12).
- UI-01a — native combat feedback widget: damage vignette, low-health pulse, death screen (2026-12-12).
- UI-01b — native quick-slot stack counts: `UQuickSlotCountOverlay` samples `ImageItem1..9` geometry and draws ×N for stacks 2+, DPI-aware and hit-test invisible; screenshot `hud-item-1001-counts.png`; 101/101 (2026-12-12).
- UI-01c — inventory-screen drag/swap: `UInventorySlotWidget`, drag to empty/merge/swap with a floating ghost, right-click half-stack split; real Win32 screenshots `inventory-drag-before/after.png`; 101/101 (2026-12-13).
- UI-01d — held half-stack: right-click picks half onto the cursor, left places all, right places one, close returns the held stack; real Win32 sequence `inventory-held-before/after.png`; 101/101 (2026-12-13).
- UI-01e — click-to-select: inventory click calls the HUD `SelectedSlotID` event, updates the highlight/name; fixed placement to resolve `WB_QuickSlots` instead of the inventory widget; real Win32 screenshot `inventory-select-after.png`; 101/101 (2026-12-13).
- UI-01f — authored item and block icons: 15 Gemini icons, `IconLibrary` runtime PNG import + cache, item/block lookup, gallery benches; `ui-01f-icon-gallery-items/blocks.png`; 105/105 (2026-12-13).
- UI-01g — native quick-slot HUD: `UQuickSlotsWidget` 9×48px slots, sodium ring, counts, breathing, reflection bridge kept, legacy `WB_QuickSlots` hidden at opacity 0 and `UI_Horror` bar collapsed per D10; `ui-01g-hud-items/blocks/inventory.png`; 106/106 (2026-12-13).
- UI-01h — native reticle + block tooltip: `UReticleWidget` 4px dot, 120ms dwell/150ms fade, icon/name/durability from the gameplay trace, `WB_HUD` retired at opacity 0; `ui-01h-hud-items/blocks/inventory.png`; 107/107 (2026-12-13).
- UI-01j — legacy HUD retirement: `WB_HUD`/`WB_QuickSlots` deleted after node/variable/interface surgery in five Blueprints; mouse wheel native `IA_SwitchItem`, RMB C++ placement, place-table at (3,2,78), purge 2→0; `ui-01i-hud-native/inventory/place-table-panel.png`; 109/109 (2026-12-13).
- UI-01k — shared themed native UI kit: `UI/UiKit` frames the panels, themes text/compact/close/glyph buttons and styles sliders, check boxes, combo boxes, scrollbars, progress bars and text fields; inventory, crafting, furnace, container, recipe book, pause, settings and main menu; 16:9/21:9/4:3 captures; ADR-0049; 109/109 (2026-12-13).
- UI-01l — authored nine-slice steel panel skins: Gemini 2048 px steel/sodium panels processed to 512 px slim/heavy skins, plus a 3:1 button plaque; `ApplyPanelSkin` uses normalized UV margins and replaces the flat faces on inventory, crafting, furnace, container, pause, settings and the new-world modal, with plaques on action buttons; 16:9/21:9/4:3 captures; 110/110 (2026-12-13).
- UI-01m — New World creation screen: 3:1 voxel dusk/Lamplighter banner, 680 px steel panel, kicker/mode chip, name and seed fields, live seed readout card, `ALÉATOIRE` randomizer and steel plaque actions; `ui-01m-new-world.png`; 110/110 (2026-12-13).
- UI-01n — themed combo-box popup: dark table rows with sodium hover/selection and the themed scrollbar; the TSR dropdown shows no white Slate sheet; `ui-01n-settings-dropdown.png`; 110/110 (2026-12-13).
- SURV-01 — day/night ecology and condition feedback: Rock Elementals and Spiders neutral by day, Eye Elementals night-only with halved beam damage and a no-lock regression test, blood-filled HP overlay, and a synthesized low-stamina breath loop driven by the Blueprint sprint meter; 115/115; ADR-0050; `ui-01o` evidence (2026-12-13).
- COMBAT-05 - unified death pipeline (UDeathPipelineSubsystem, ADR-0029) (2026-12-12).
- COMBAT-06 - data-driven camera/hit/VFX/SFX cues, asset-free v1 (ADR-0030) (2026-12-12).
- LIGHT-01 - generator/coal fuel/powered lamp with local power field (ADR-0031) (2026-12-12).
- LIGHT-02a - battery backup: charge 5 s/s in the generator field, 1 s/s draw when offline, 600 s capacity; generator-or-battery lamp power; 98/98 (2026-12-12).
- LIGHT-02b - cable network: Cable block, 6-neighbour flood fill from generator/batteries, network lamps and battery drain attribution; 98/98 + standalone generator→cables→lamp→battery report (2026-12-12).
- LIGHT-02c - battery persistence: World.dat v4 battery voxel/charge table, v1–v3 readable, clamps; 98/98; indicator/EU/shedding remain (2026-12-12).
- LIGHT-02d - battery charge indicator: pooled cyan halo above charged batteries, refresh on 0↔positive; 98/98; clear PIE capture remains (2026-12-12).
- LIGHT-02e - EU accounting: 1 EU = one lamp-second, generator 5 EU/s, battery 3 EU/s discharge cap, generator-first priority, deterministic voxel-order shedding, surplus charging; standalone 5-lamp run powered 3/shed 2; 98/98 (2026-12-12).
- VOX-02 - edit-safe heightmaps and heightmap-led spawn scan (2026-12-12).
- LOOT-02 - chapel container one-time loot and persisted looted ids (ADR-0032) (2026-12-12).
- UI-02a - live 9-slot inventory and Angel threat rim (ADR-0033) (2026-12-12).
- VOX-03a - immutable chunk snapshots and revision rejection (2026-12-12).
- VOX-03b - pure snapshot mesher, parity test and opt-in async publication (2026-12-12).
- VOX-03b-perf - deferred neighbour remesh, dirty-only light scan, cached mesh lookups, async cook by distance; async mesh now default (2026-12-12).
- VOX-04a - worker terrain generation with nearest-first publication, mesh-job coalescing, load-safe mob activation and damage gate; load 15.2 -> 8.5 s, streaming p99 22.35 -> 19.92 ms, 86/86 (ADR-0037) (2026-12-12).
- VOX-04b - dedicated greedy collision mesh, invisible collision PMC, entity-activation gate and pawn collision guard; load 8.5 -> 2.6 s, walk 0% >16.7 ms, 0 falls/stuck, 89/89 (ADR-0038) (2026-12-12).
- PERF-11 - Phase C in-run UI A/B: UI+Slate 0.41 ms GT / 0 GPU, target <1.5 ms met; trace throttles reverted (no gain); NoUI bench diagnostics (2026-12-12).
- VOX-04c - worker-extracted torch/lamp sources, cached light queries and exact direct sky scan; 92/92; mob bench 86 mobs, GT p50 4.47 ms, 0 stuck/falls/errors (ADR-0039) (2026-12-12).
- ITEM-01a - JSON item registry, item-id quick slots with legacy block mirror, save v3, registry icons/names, `mdw.Items.Give`; 95/95; Iron Ingot inventory screenshot (ADR-0040) (2026-12-12).
- ITEM-01b - item-id smelting recipes/API (ore→ingot/charcoal, coal/charcoal fuel), `SmeltItemById` + `mdw.Smelt`; legacy BP path unchanged; 96/96 (2026-12-12).
- ITEM-02a - generic item pickups: ItemID authoritative, icon-proxy mini-cube, merge by item id, non-block drops; 97/97 (2026-12-12).
- ITEM-02b - native item furnace: separate item-mode state, interaction loads ore/fuel and collects ingots, legacy BP panel intact; 98/98 (2026-12-12).
- ITEM-02c - native furnace panel: FOURNAGE UI (ore/fuel/output, progress, collect/close), opened on interaction; screenshot in `production/evidence/furnace-panel.png`; 98/98 (2026-12-12).
- ITEM-02d - native POI container panel: contents query, RELIQUAIRE/rows/take-all/close, barrel interaction opens it; screenshot `production/evidence/container-panel.png`; 98/98 (2026-12-12).
- ITEM-02e - per-stack container take (PRENDRE per row) + remaining-state persistence in save v5; 98/98; updated screenshot (2026-12-12).
- ITEM-02f - non-block items in the legacy HUD: ItemID-aware icon/name (iron ingot screenshot `production/evidence/hud-item-1001.png`); count text needs the UI-01 asset restyle; 98/98 (2026-12-12).
- CRAFT-01a - JSON recipe registry: 13 shaped/shapeless recipes, trimmed-shape matching, station eligibility, mirror opt-in, strict validation, `mdw.Craft.List`; 100/100 (2026-12-12).
- CRAFT-01b - native ÉTABLI 3×3 panel: click-to-place/return, live output preview, FABRIQUER consumes exact cells, close returns materials; screenshots `crafting-panel.png`/`crafting-result.png`; 101/101 (2026-12-12).
- CRAFT-01c - real drag/drop: inventory→grid, grid→inventory, grid→grid, slot→slot swap/merge with a floating icon/count ghost; Win32-driven screenshots `craft-drag-before/mid/after.png`; 101/101 (2026-12-12).
- CRAFT-01d - right-click half-stack split: `GetStackSplitCount` rounds up (7→4), exact slot → grid or grid → inventory, status feedback; Win32 right-click screenshots `craft-split-before/after.png`; 101/101 (2026-12-13).
- CRAFT-01e - portable 2×2 hand crafting in the inventory: four hand cells, live Crafting Table/sticks/torch preview, FABRIQUER consumes exact cells and grants the output, close returns the grid; real Win32 sequence `inventory-craft-before/grid/after.png`; 101/101 (2026-12-13).
- CRAFT-01f - recipe book in ÉTABLI: craftable-first recipe rows (icon/name/ingredients), TOUT/FABRICABLES filter, click auto-fills the 3×3 grid; real Win32 row click + FABRIQUER, screenshots `recipe-book-before/filled/crafted.png`; 102/102 (2026-12-13).
- CRAFT-01g - shared recipe book in the portable 2×2: `URecipeBookWidget` used by both panels; hand rows auto-fill the 2×2, real Win32 row click + FABRIQUER, screenshots `inventory-book-before/grid/after.png`; 102/102 (2026-12-13).
- CRAFT-01h - acquisition recipes: furnace (8 cobblestone), generator (8 iron around a furnace), lamp (4 iron + glass), battery (4 iron + coal), cable (1 iron → 6); book furnace row + FABRIQUER screenshots `recipe-furnace-before/filled/crafted.png`; 102/102 (2026-12-13).
- CRAFT-01i - crafted table loop: C++ placement consumes the selected item and refreshes the HUD, then interaction opens ÉTABLI; `-VoxelBenchPlaceTable` log + `place-table-before/after/panel.png`, table purge 1→0; 103/103 (2026-12-13).
- ITEM conservation - quick-slot totals across remove/split/merge never duplicate or lose items; 103/103 (2026-12-13).
- ITEM conservation (containers/furnaces) - pure `TakeContainerStack` total conservation + rejection paths, and 7-ore furnace cooking with input+output=ore, fuel never rising, empty input creating nothing; 109/109 (2026-12-13).
- HUD performance A/B - fixed pose 1440p no mobs: HUD +0.25 ms GT p50 / +0.47 ms p95, frame unchanged; 15-min soaks attributed to mob/weather variance (run 1 passes p95 11.93 / p99 16.35); 109/109 (2026-12-13).
- UI layout - ÉTABLI and inventory panels verified at 21:9 (2560×1080) and 4:3 (1600×1200), book scrolls; screenshots `ui-craft-21x9/4x3.png`, `ui-inventory-21x9/4x3.png` (2026-12-13).
- CRAFT-02 - per-voxel furnaces: `FItemFurnaceState` map keyed by block voxel, independent cooking, break drops, World.dat v7 with v6 migration; restore screenshot `furnace-per-voxel-restored.png`; 102/102; ADR-0044 (2026-12-13).
- SPWN-03 - spawn gate, loading screen held until the render ring is meshed, chunk audit and fall/respawn rescue (2026-12-12).
- SPWN-04 - Phase A: loading gate in PIE, StateTree errors removed, mob placement/controllers, mesh audit skip, degenerate-triangle filter, 84/84 (2026-12-12).
- PERF-03 - height-bounded generation/mesh/light loops; focused PIE 9.2 s load, 0 empty, >2 min soak (2026-12-12).
- PERF-12 - 15-minute acceptance soak: 2026-12-12 avg 7.95/p95 9.99/p99 11.02, 0 empty chunks/falls; 2026-12-13 revalidation after crafting/furnace work avg 8.28/p95 10.52/p99 11.58, continue 6.14 ms; evidence `acceptance-soak-15-min-2026-12-13.md` (2026-12-13).
- PERF-04 - standalone runtime benchmark with GT/RT/GPU/draws and warmup/quit auto-run (2026-12-12).
- UI idle invalidation guard: damage overlay and threat scan only write when values change (2026-12-12).
- Research - extreme optimization catalog and 2010/UE5 feasibility report (2026-12-12).
- REL-01 — historical release-note banners.
- REL-02 – v0.4.0-alpha release notes (fourth pre-release, "The Depths, Machines & Native UI Update") and the first standalone Windows x64 Shipping build: 812 MB installed / 563 MB zip, SHA-256 recorded, packaged main menu → New World → gameplay verified; `RELEASE_v0.4.0-alpha.md` (2026-12-13).
- REL-03 – v0.5.0-alpha release notes (fifth pre-release, "Sound, Subtitles & Accessibility"): procedural audio, native subtitles, crosshair fade, live UI scale and colourblind-safe cues; 820,364,049 bytes installed / 571,858,519 zip; GitHub release `0.5`; `RELEASE_v0.5.0-alpha.md` (2026-12-14).
- SIM-01/02 — fixed-step clock, scheduler, chunk domains, tickets.
- SPWN-01 — solo spawn distribution + physical floor trace.
- ENT-01/02 — entity records, activation, `Entities.dat`, soft despawn.
- COMBAT-01/02 — GAS stats, melee, knockback, DOTs, death/respawn.
- SKY-01 — Celestial Vault sky.
- SKY-02 — new worlds start at noon (vault physical daylight).

---

## 13. Change Log

| Date | Change |
|---|---|
| 2026-12-09 | Initial board: S01 current, M1–M5 sprint plan, capacity truth check, 50 remaining backlog items split into 76 cards. |
| 2026-12-14 | v0.5.0-alpha shipped: AUDIO-01/02 v1, UI-01i, UI-03 and REL-03 Done; 118/118. |
