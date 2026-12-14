# LAMPLIGHTER Roadmap

**Status:** Active
**Last updated:** 2026-12-12
**Owners:** Producer (plan), Technical Director (technical gates), Creative Director (phase intent)
**Canonical technical backlog:** `Docs/architecture/minecraft-gap-register.md`
**Work items:** `production/BACKLOG.md`
**Architecture decisions:** `Docs/architecture/README.md`

This roadmap describes **milestones and gates**, not a promise of dates. Targets are quarter-level
with an explicit confidence; they move only when a gate fails or scope is cut.

---

## 1. Current Position

| Field | Value |
|---|---|
| Product stage | Production — Alpha foundation |
| Last release | `v0.5.0-alpha` (2026-12-14), procedural audio/subtitles/accessibility |
| Build | `LamplighterEditor` builds on UE 5.8.2 at `F:\Developpement\UE_5.8` |
| Automation | **118/118 Success** (2026-12-14) |
| Working tree | Clean for code/docs after the height-bounded chunk commit; unrelated content/editor changes excluded |
| Core architecture | ADR-0020 (simulation), ADR-0021 (Angel), ADR-0022 (records), ADR-0023 (GAS combat), ADR-0024 (Celestial Vault), ADR-0025 (soft despawn), ADR-0026 (save v2), ADR-0027 (POI), ADR-0028 (typed damage), ADR-0029 (death pipeline), ADR-0030 (combat cues), ADR-0031 (light/power v1), ADR-0032 (container loot), ADR-0033 (inventory UI) |
| Biggest technical blocker | Async voxel pipeline / paletted storage / light |
| Biggest gameplay blocker | ITEM-01a registry/id storage, ITEM-01b recipe API, ITEM-02a pickups and ITEM-02b native furnace done 2026-12-12; item furnace panel, containers/view model and multi-nest ecology (AI-02b) remain |

What is already playable:

- voxel terrain, mining/placement, crack overlay, crafting/smelting (per-voxel furnaces),
  quick slots, inventory drag/split/held stack, containers, day/night, weather, native UI
  (menu/pause/settings/loading), procedural audio, subtitles and live accessibility;
- nineteen rebindable inputs (movement, jump, mine, place, quick slots, inventory, close, drop)
  persisted in `GameUserSettings.ini`;
- four classic mobs + `BP_WeepingAngel`, navigation, natural solo spawns, soft/hard despawn,
  day-neutral ecology, night convergence and the chapel nest;
- GAS stats and combat: melee, knockback, armor, stamina, burning/poison DOTs, death/respawn,
  damage vignette, death screen, live inventory/threat rim, typed damage cues, generator/lamp,
  cables/battery, edit-safe heightmaps;
- entity records with a chunk spatial index, chunk simulation domains, Celestial Vault sky;
- one deterministic authored POI (abandoned chapel) with a two-Angel nest, persisted across
  save/load; loot containers with one-time per-stack state;
- world save v7: player transform/vitals, time/weather, quick slots, chunks, records, POIs,
  batteries and per-voxel furnaces, with Continue and corruption fallback;
- 118 automation tests and a deterministic simulation foundation in shadow mode.

What is not yet a game loop:

- only one POI family exists; the full content/ruin kit is still ahead;
- status effects are still limited to the authored burning/poison DOTs (generic COMBAT-04 and
  effect persistence remain);
- items have a registry and furnace/crafting depth, but not full components/loot tables;
- cameras, colony and multiplayer are not implemented;
- performance at large render distances and 192-block height is unproven.

---

## 2. Product Phases

The design pillars define three player phases; the milestones deliver the systems in that order.

| Phase | Player experience | Roadmap milestone |
|---|---|---|
| Phase 1 — Vulnerability | One torch, one dark corridor, the first Angel | M1 |
| Phase 2 — Competence | Light perimeter, first powered lights, first safe POI | M1–M2 |
| Phase 3 — Mastery | Cameras, generators, colony, delegated watching | M3–M4 |

---

## 3. Milestones

| ID | Milestone | Target | Confidence | Status |
|---|---|---|---|---|
| M0 | Foundation complete | 2026-12-09 | High | **Done** |
| M1 | Playable Horror Slice | End Q1 2027 | Medium | In progress |
| M2 | Systems Depth | End Q2 2027 | Medium | Not started |
| M3 | World Scale | End Q3 2027 | Low | Not started |
| M4 | Content Alpha | End Q4 2027 | Low | Not started |
| M5 | Beta / Release | 2028 | Low | Not started |

### M0 — Foundation complete (Done 2026-12-09)

Exit criteria met:

- [x] Voxel terrain, mining, placement, crafting/smelting, inventory/quickslots.
- [x] Day/night, weather, Celestial Vault sky, UI menu/pause/settings/loading.
- [x] Mob Blueprints, navigation, natural spawns, soft/hard despawn.
- [x] Angel core component and `BP_WeepingAngel`.
- [x] GAS stats/combat, armor, stamina, DOTs, knockback, death/respawn.
- [x] Chunk simulation domains and entity records.
- [x] 79 automation tests green (2026-12-12); deterministic simulation foundation in shadow mode.
- [x] Architecture index, gap register, and this roadmap exist.

Known debt accepted into M1: `LogTemp` usage, no automated PIE runner. Blueprint CDO drift and
CI are resolved (CONTENT-01, QA-03).

### M1 — Playable Horror Slice (Target end Q1 2027, medium confidence)

Goal: a 15-minute loop that a new player can complete without developer intervention.

Scope:

1. **Angel runtime loop**
   - [x] PIE-verify stalk, observation latch, contact kill, breach, and invulnerability
     (2026-12-12 evidence).
   - [x] First Angel nest at an authored POI; dormancy/activation through entity records
     (chapel, 2 Angels, 2026-12-12).
   - [x] Basic convergence behavior at night (v1: 1 + DayCount/3, cap 6, 2026-12-12).
2. **First POI**
   - [x] Authoring brief for one POI type (`design/levels/poi-01-abandoned-chapel.md`).
   - [x] Section-local POI index and deterministic placement for one authored POI type.
   - [x] Loot/evidence props, a functional Angel nest and one-time chapel container loot (LOOT-02, 2026-12-12; native container panel ITEM-02d, 2026-12-12).
   - [x] POI persisted and restored across save/load.
3. **Light and power v1**
   - [x] Generator, coal fuel budget and first powered lamp (LIGHT-01, ADR-0031, 2026-12-12). Torches stay infinite.
   - [x] Darkness still gates Angel movement; powered light is a real resource sink.
   - [x] Battery backup (LIGHT-02a, 2026-12-12; charge/discharge, generator-or-battery lamps).
   - [x] Cable network (LIGHT-02b, 2026-12-12; 6-neighbour flood fill; standalone generator→cables→lamp→battery validated).
   - [x] Battery persistence (LIGHT-02c, 2026-12-12; World.dat v4, v1–v3 readable).
   - [x] Battery charge indicator (LIGHT-02d, 2026-12-12; pooled cyan halo).
   - [x] EU accounting, source priority and circuit shedding (LIGHT-02e, 2026-12-12; ADR-0041).
4. **Combat feedback**
   - [x] Damage vignette, low-health pulse and player death screen (UI-01a, 2026-12-12).
   - [x] Hit cue, camera shake, type-coloured vignette and procedural impact VFX/SFX (COMBAT-06 v1, 2026-12-12).
   - [ ] Final authored hit VFX/SFX and respawn feedback (AUDIO-01/art polish).
   - [x] Damage types v1 (melee, projectile, explosion, fire, fall, poison, contact, magic)
     and typed armor/lethality rules (ADR-0028).
   - [x] One cross-actor death pipeline (COMBAT-05, ADR-0029, 2026-12-12).
5. **Save/load v2**
   - [x] World, chunks, entity records, player position/vitals, time/weather, quick slots, POIs
     (2026-12-12, ADR-0026/0027).
   - [ ] Active effects remain COMBAT-04.
   - [x] Continue button loads the saved state; corruption fallback.
6. **Performance gate**
   - 60 FPS target on the reference machine; gameplay systems under 4 ms.
   - No new synchronous generation/remesh spikes in the 15-minute route.
   - [x] Standalone 15-minute soak: avg 7.95 ms, p95 9.99, p99 11.02, 0 empty chunks,
     save/continue OK (PERF-12, 2026-12-12); revalidated after crafting/furnace work:
     avg 8.28, p95 10.52, p99 11.58 (2026-12-13); v0.5 flat-run soak avg 6.63, p95 9.20,
     p99 10.38, 0.0 % over 16.7 ms (2026-12-14). Manual route remains.

Exit gate:

- A fresh save can be played for 15 minutes: explore → encounter → hide/fight → loot → save →
  quit → continue with the same world state.
- Angel contact, breach, and observation are PIE-verified with evidence.
- Full suite green; no P0/P1 regression.

### M2 — Systems Depth (Target end Q2 2027, medium confidence)

Goal: replace the remaining block-proxy systems and make the economy legible.

Scope:

- Item registry, stacks, components, authoritative player/container inventories; native HUD
  stack counts, inventory drag/swap + half-split, held half-stack cursor and click-to-select
  (UI-01b/c/d/e, 2026-12-13).
- Data-driven recipe registry + native 3×3 and portable 2×2 crafting panels with drag/drop,
  half-stack split, shared recipe book, furnace/power recipes and a validated crafted-table
  place/interact loop (CRAFT-01, 2026-12-13), item furnace persistence and per-voxel furnace
  states in save v7 (CRAFT-02b, 2026-12-13).
- Loot tables with context (killer, tool, explosion), XP pipeline, death vs despawn distinction.
- Generic status effects (duration/amplifier/immunity/stacking) on top of GAS.
- Save schema v3: inventories, effects, furnaces, POI state; async save I/O foundation.
- UI view models for inventory/crafting without UI-owned state.

Exit gate:

- Item-count conservation property tests pass (quick-slot remove/split/merge done 2026-12-13;
  container/furnace conservation remains).
- Crafting/furnace outputs are deterministic and consume exact inputs.
- Loot never uses block proxies; death drops differ from despawn.
- Save/load round-trips inventories and active effects.

### M3 — World Scale (Target end Q3 2027, low confidence)

Goal: make the world technically able to carry the horror ecology at scale.

Scope:

- Async voxel pipeline: paletted sections, heightmaps, immutable snapshots, worker generation/
  light/meshing/collision, revision-validated publication.
- Incremental sky/block light and scheduled block ticks.
- 192-block world height migration, render distance targets, LODs.
- Async navigation snapshots/path cache; Brain activities and typed sensors.
- POI index at scale, POI/NPC schedules, colony v1, cameras/operator, power dependencies.
- Performance budgets verified with Unreal Insights.

Exit gate:

- No synchronous chunk generation/remesh on the Game Thread in the reference route.
- Stale worker results are rejected; chunk boundary seams are covered by tests.
- 192-height reference world meets the agreed p95/p99 frame budget.
- 20+ active mobs plus Angel nests remain within the gameplay budget.

### M4 — Content Alpha (Target end Q4 2027, low confidence)

Goal: content-complete alpha.

Scope:

- All planned biomes/POIs, Angel nests and Source objective, colony and cameras.
- Audio direction and implementation, UI/HUD final pass, art/lighting polish.
- Balance pass across combat, loot, crafting, light/power, and Angel pressure.
- Localization readiness, accessibility pass, save migration policy.
- Release checklist and alpha gate review.

Exit gate:

- Feature-complete against the approved GDD scope.
- No P0 bugs; known issues documented.
- Localization and accessibility minimums met.
- Alpha playtest report with go/no-go.

### M5 — Beta / Release (2028, low confidence)

Scope: performance hardening, certification, store pages, build pipeline, launch checklist,
post-launch plan. Gate: `/release-checklist` and `/launch-checklist` pass.

---

## 4. Next Three Sprints

### Sprint 01 — Architecture and horror-slice readiness (2026-12-09 → 2026-12-22)

- [x] Correct engine/project paths and audit the documentation (`D:` is the real machine).
- [x] Refresh ADR index/status and the technical gap register.
- [x] Create this roadmap and `production/BACKLOG.md`.
- [ ] Angel-specific PIE validation: stalk, contact, breach, dormancy.
- [ ] Update `BP_Mob_*` CDOs so the editor no longer shows stale `MobDefinition` values.
- [x] Add "historical/superseded" banners to older release notes.
- [ ] Define the first POI + Angel nest authoring brief.

### Sprint 02 — Async voxel foundation

- [ ] Paletted section storage types and tests.
- [x] Heightmap maintenance, queries and spawn scan start (VOX-02, 2026-12-12).
- [x] Immutable chunk snapshot and revision rejection types (VOX-03a, 2026-12-12).
- [x] Worker mesh prototype over immutable snapshots behind a CVar (VOX-03b, 2026-12-12; default off).
- [x] Streaming perf pass: deferred neighbour remesh, cached lookups, async cook by distance; async mesh default on (2026-12-12; p99 31.27 → 14.90 ms).
- [x] Worker chunk generation behind a CVar (VOX-04a, 2026-12-12; async default, 86/86).
- [x] Benchmark before/after on a fixed route (VOX-04a: streaming p99 22.35 → 19.92 ms; load 15.2 → 8.5 s).
- [x] Dedicated greedy collision mesh and streaming guard (VOX-04b, 2026-12-12; load 8.5 → 2.6 s, 89/89).
- [x] Worker-extracted light sources and cached light queries (VOX-04c, 2026-12-12; 92/92; mob bench GT 4.47 ms).

### Sprint 03 — Async publication and POI index

- [ ] Revision-validated mesh/collision publication.
- [ ] Cancellation/stale-result tests.
- [ ] Section-local POI index and first POI record.
- [ ] Entity record spatial index.
- [ ] Angel nest activation through POI + record tickets.

---

## 5. Critical Path

```text
Async voxel pipeline
  -> 192 height / large render distance
  -> POI population at scale
  -> Angel nests + convergence
  -> colony/cameras/power
  -> content alpha
```

Parallel tracks that do not block the critical path:

- combat feedback/audio/UI polish;
- typed damage + status effects;
- item/inventory/recipe data model (needed before loot/crafting depth);
- save schema work (starts now, integrates continuously).

---

## 6. Roadmap Risks

| Risk | Impact | Mitigation |
|---|---|---|
| Async voxel rewrite slips | Blocks 192 height, POI scale, performance | Land in small packages behind CVars; benchmark each package |
| Angel runtime is not fun/readable | Identity risk | PIE-validate early in M1; iterate on light/observation feedback before content scale |
| Solo capacity vs scope | Schedule | Cut list per milestone; no milestone without a gate |
| Blueprint CDO drift | Misleading tuning | Runtime definitions remain authoritative; clean CDOs in Sprint 01 |
| Documentation drift | Wrong decisions | Gap register + roadmap + backlog reviewed at each gate |
| UE 5.8 API drift | Build breaks | Verify against installed engine source; ADR-0024 plugin is Beta |

---

## 7. Change Log

| Date | Change |
|---|---|
| 2026-12-09 | Initial roadmap: M0 closed, M1–M5 defined, next three sprints, path correction |
