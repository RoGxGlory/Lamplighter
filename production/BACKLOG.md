# LAMPLIGHTER Backlog

**Status:** Active
**Last updated:** 2026-12-13
**Owner:** Producer
**Technical detail:** `Docs/architecture/minecraft-gap-register.md`
**Milestones:** `production/ROADMAP.md`
**Sprint board:** `production/KANBAN.md`
**Architecture:** `Docs/architecture/README.md`

This is the single prioritized work list. The gap register remains the deep technical analysis;
this backlog is the executable order. An item is only `Done` when its acceptance check and the
full automation suite pass.

---

## 1. Status Legend

| Status | Meaning |
|---|---|
| **Done** | Implemented, verified, documented |
| **In progress** | Active in the current sprint |
| **Next** | Ready and scheduled for the next sprint |
| **Later** | Accepted, not scheduled |
| **Blocked** | Cannot start until a dependency clears |

Priority: **P0** blocks the current milestone; **P1** required for M1/M2; **P2** required for M3;
**P3** post-alpha or opportunistic.
Size: **S** ≤ 1 day, **M** 2–5 days, **L** 1–2 weeks, **XL** 3+ weeks.

---

## 2. Current Sprint Focus

The live board is `production/KANBAN.md` §4. S02 is the active sprint; the S11 UI/perf cards
(UI-01a–f, PERF-12, CRAFT-01f–i) are being closed opportunistically. Latest slices: authored
item/block icons (UI-01f), themed native UI kit (UI-01k), authored nine-slice steel panel skins
(UI-01l), new-world creation screen (UI-01m), crafted table place/interact loop,
conservation + 21:9/4:3 layout validation, per-voxel furnaces, and the 15-minute soak. Update status on the board, not here, so there is
one source of truth.

---

## 3. Epics

| Epic | Scope | Current state |
|---|---|---|
| ARCH | ADRs, system docs, registries, path hygiene | Healthy; 0001–0050 indexed |
| SIM | Fixed-step clock, scheduler, chunk domains, cadence migration | Foundation done in shadow mode |
| VOX | Paletted storage, heightmaps, async gen/light/mesh/collision, 192 height | Heightmaps + async generation/mesh/light/collision done (ADR-0037/0038/0039); 192 height remains |
| ENT | Entity records, activation, spatial index, persistence | v1 done; chunk spatial index done 2026-12-12 |
| AI | Goals, memory, perception, Brain activities, Angel behavior | v1 done; PIE validated; chapel nest + nightly convergence v1 done; multi-nest/ecology next |
| NAV | A* snapshots, async paths, capability profiles | v1 done; async next |
| SPWN | Caps, placement, solo distribution, despawn, ecology | v1 done; chapel nest tickets done; convergence v1 done; other POI families next |
| COMBAT | GAS stats, damage, effects, death, feedback | v1 + typed damage + death pipeline + death screen + cue layer done; status effects (COMBAT-04) next |
| ITEM | Item registry, stacks, inventories, containers | Registry + item-id quick slots + pickups + containers + conservation + authored icons done (ADR-0040/0045) |
| CRAFT | Recipes, furnaces, processing | 18-recipe JSON registry, 3×3/2×2 panels, recipe book, per-voxel furnaces + save v7 done (ADR-0042/0043/0044) |
| LOOT | Loot tables, XP, context | Chapel container one-time loot + per-stack take/persistence done; full tables next |
| SAVE | Snapshots, versioned schemas, async I/O | v7 world/player/time/weather/quick slots, per-voxel furnaces, containers, records/chunks, POI state; async pending SAVE-02 |
| POI | POI index, placement, structures, nests | Chapel v1 done 2026-12-12 (region grid, deterministic layout, chunk index, two-Angel nest); other families next |
| LIGHT | Torches, generators, powered lights, power budget | Generator/lamp/cables/battery + EU accounting/shedding/save done; multi-circuit soak next |
| CAM | Cameras, operator, observation staffing | Design only |
| COLONY | NPC schedules, jobs, recruitment, persistence | Design only |
| UI | HUD, inventory, crafting, death, accessibility | Combat feedback, live inventory/threat rim, drag/drop, held stack, click-to-select, 2×2 book, authored icons done; full HUD restyle + accessibility next |
| AUDIO | Direction, SFX, music, mix | Audio GDD draft exists; not implemented |
| PERF | Budgets, benchmarks, LODs, profiling | Harness + 15-minute soaks; 1440p upscalers/FG audited; HUD fixed-pose A/B +0.25 ms GT; async gate pending |
| QA | Tests, CI, PIE automation, release gates | 118 automation tests; self-hosted CI build/test workflow |
| RELEASE | Versioning, store, certification, notes | v0.5.0-alpha packaged Shipping build; notes current |
| CONTENT | POIs, mobs, art, animations, levels | Core content exists; POI/nest content next |

---

## 4. Backlog

### P0 — Blocks M1 (Playable Horror Slice)

| ID | Item | Epic | Size | Status | Depends | Source |
|---|---|---|---|---|---|---|
| ARCH-01 | Correct engine/project paths to `F:` and remove false `D:` claims | ARCH | S | **Done** | — | 2026-12-08 audit |
| ARCH-02 | Refresh ADR index/status (0026 Accepted) | ARCH | S | **Done** | — | `Docs/architecture/README.md` |
| ARCH-03 | Publish `ROADMAP.md` and `BACKLOG.md` | ARCH | S | **Done** | — | this file |
| QA-01 | Full automation suite green at 68/68 | QA | S | **Done** | — | 2026-12-12 run |
| QA-02 | PIE combat/spawn/movement/grounding/respawn smoke | QA | M | **Done** | — | EngineWire session |
| AI-01 | Angel PIE validation: stalk, contact, breach, dormancy | AI | M | **Done** | — | `production/evidence/ai-01-angel-pie-2026-12-12.md` |
| CONTENT-01 | Clean `BP_Mob_*` CDO `MobDefinition` values | CONTENT | S | **Done** | — | Audit item 39 |
| REL-01 | Add historical banners to v0.2/v0.3 release notes | RELEASE | S | **Done** | — | Audit item 42 |
| REL-02 | v0.4.0-alpha release notes + Windows Shipping package | RELEASE | M | **Done** | UI-01n | 116/116; 820 MB build / 572 MB zip, SHA recorded; packaged main menu, New World screen and gameplay verified; rebuilt after UI-01p |
| REL-03 | v0.5.0-alpha release notes + Windows Shipping package | RELEASE | M | **Done** | AUDIO-01/UI-01i/UI-03 | 118/118; 820,369,169 bytes installed / 571,860,620 zip; 15-min soak avg 6.63/p95 9.20/p99 10.38; procedural audio, subtitles, crosshair fade, live accessibility; GitHub release 0.5 |
| POI-01 | First POI + Angel nest authoring brief | POI | S | **Done** | AI-01 | `design/levels/poi-01-abandoned-chapel.md` |
| SPWN-01 | Solo spawn distribution + physical floor trace | SPWN | L | **Done** | — | ADR-0025, PIE |
| ENT-01 | Entity records, activation, versioned `Entities.dat` | ENT | L | **Done** | — | ADR-0022 |
| ENT-02 | Soft despawn + `bPersistent` round-trip | ENT | M | **Done** | ENT-01 | ADR-0025 |
| COMBAT-01 | GAS stats, instant/periodic effects, armor, stamina | COMBAT | XL | **Done** | — | ADR-0023 |
| COMBAT-02 | Melee, knockback, DOTs, death/respawn | COMBAT | L | **Done** | COMBAT-01 | ADR-0023 |
| SIM-01 | Fixed-step clock + deterministic scheduler | SIM | XL | **Done** | — | ADR-0020 |
| SIM-02 | Chunk simulation domains + player tickets | SIM | L | **Done** | SIM-01 | Gap register §1 |
| SKY-01 | Celestial Vault sky/time-of-day | ARCH | M | **Done** | — | ADR-0024 |
| SKY-02 | New worlds start at noon (vault physical daylight) | ARCH | S | **Done** | — | Day/night GDD §9.6 |

### P1 — M1/M2

| ID | Item | Epic | Size | Status | Depends | Source |
|---|---|---|---|---|---|---|
| VOX-01 | Paletted section storage + packed words | VOX | XL | **Next** | — | ADR-0011 |
| VOX-03b | Pure snapshot mesher + async publication | VOX | L | **Done** |
| VOX-03b-perf | Streaming remesh budget, cached lookups, proximity async cook | VOX | M | **Done** | VOX-03b | A/B evidence 2026-12-12; async mesh default on |
| VOX-03a | Immutable chunk snapshots + revision rejection | VOX | M | **Done** |
| VOX-02 | Heightmaps for spawn/light queries | VOX | L | **Done** | — | ADR-0011; edit-safe heightmaps + spawn scan, PIE 2026-12-12 |
| VOX-03 | Immutable chunk snapshots + revision publication | VOX | XL | **Next** | VOX-01 | ADR-0011 |
| VOX-04a | Worker terrain generation + nearest-first publication | VOX | L | **Done** | VOX-03b | ADR-0037; 86/86; load 15.2 → 8.5 s; streaming p99 22.35 → 19.92 ms; async default |
| VOX-04b | Dedicated greedy collision mesh + streaming guard | VOX | L | **Done** | VOX-04a | ADR-0038; 89/89; load 8.5 → 2.6 s; fly p99 15.69 ms (0.3 % >16.7), walk 0 % >16.7; 0 falls/stuck |
| VOX-04c | Worker-extracted light sources + cached queries | VOX | L | **Done** | VOX-04b | ADR-0039; 92/92; mob bench GT p50 4.47 ms with 86 mobs; 0 stuck/falls/errors; full lightmap remains VOX-06 |
| VOX-04 | Async generation/light/meshing/collision | VOX | XL | **Done v1** | VOX-04a/b/c | ADR-0011/0012; remaining full light propagation (VOX-06); no async cook on the PMC trimesh |
| VOX-05 | Incremental sky/block light | VOX | XL | **Later** | VOX-03 | Gap register §2 |
| ENT-03 | Section/chunk spatial index for records | ENT | L | **Done** | ENT-01 | ADR-0022 |
| POI-02 | Section-local POI index | POI | L | **Done** | POI-01 | Gap register §13 |
| SPWN-02 | POI/nest spawn tickets and activation | SPWN | L | **Done** | POI-02, ENT-03 | Gap register §7 |
| SPWN-03 | Spawn gate, loading screen, chunk audit and fall rescue | SPWN | L | **Done** | SPWN-02 | PIE 2026-12-12; player/mob fall-through, holes and respawn fixed |
| SPWN-04 | Phase A: PIE loading gate, StateTree/mob/mesh/degenerate fixes | SPWN | M | **Done** | SPWN-03 | 84/84; PIE 2026-12-12; 0 errors, 0 empty meshes, mobs move/possessed |
| AI-02 | Angel nests + convergence | AI | XL | **Done (v1: chapel nest + nightly convergence)** | POI-02, SPWN-02 | `weeping-angels.md` |
| AI-03 | Brain activities + typed sensors | AI | XL | **Later** | AI-02 | Gap register §5 |
| NAV-01 | Async A* over snapshots + path cache | NAV | L | **Later** | VOX-03 | Gap register §6 |
| COMBAT-03 | Typed damage context/tags (melee/projectile/explosion/fire/fall) | COMBAT | L | **Done** | COMBAT-01 | Gap register §11 |
| COMBAT-04 | Generic status effects (duration/amplifier/immunity/stacking) | COMBAT | XL | **Later** | COMBAT-03 | Gap register §11 |
| COMBAT-05 | One death pipeline + death screen | COMBAT | M | **Done** | COMBAT-03 | ADR-0029; player panel UI-01a; PIE evidence 2026-12-12 |
| COMBAT-06 | Gameplay cues/hit VFX/SFX/camera feedback | COMBAT | M | **Done** | - | ADR-0030; v1 asset-free cues + PIE captures 2026-12-12 |
| ITEM-01a | Item registry + item-id quick slots + save v3 | ITEM | L | **Done** | — | ADR-0040; 95/95; JSON registry, IDs 1000+, BlockID mirror, Iron Ingot screenshot |
| ITEM-01b | Item-id smelting recipes/API + native furnace | ITEM | M | **Done** | ITEM-01a | 98/98; ore→ingot/charcoal, coal/charcoal fuel; `SmeltItemById`, `mdw.Smelt`, native furnace service on interaction; legacy BP path unchanged |
| ITEM-01 | Item registry + stack/component model | ITEM | XL | **In progress** | ITEM-01a/01b | Furnace UI, HUD, containers, 3×3/2×2 crafting and quick-slot conservation test done; container/furnace conservation tests added; view-model/drag/drop polish remains |
| ITEM-02a | Generic item pickups + non-block drops | ITEM | M | **Done** | ITEM-01a | 97/97; ItemID identity, icon-proxy mesh, merge by item id; authored visuals/containers remain |
| ITEM-02b | Native item furnace service | ITEM | S | **Done** | ITEM-01b | 98/98; interaction loads ore/fuel and collects ingots; legacy BP panel still opens |
| ITEM-02c | Native item furnace panel | ITEM | M | **Done** | ITEM-01b | 98/98; FOURNAGE panel (ore/fuel/output, progress, collect/close) opened on interaction; screenshot |
| ITEM-02d | Native POI container panel | ITEM | M | **Done** | POI/ITEM-01a | 98/98; contents query + RELIQUAIRE panel with row icons/names/counts, take-all/close; screenshot |
| ITEM-02e | Per-stack container take + remaining persistence | ITEM | M | **Done** | ITEM-02d | 98/98; FPOIContainerState, per-row PRENDRE, save v5, v1–v4 readable |
| ITEM-02f | Non-block items in the legacy quick-slot HUD | ITEM | S | **Done** | ITEM-02e | 98/98; ItemID-aware icon/name, iron ingot screenshot; count text needs UI-01 asset change |
| ITEM-02 | Authoritative inventories/containers | ITEM | XL | **Next** (02f) | ITEM-01 | View model/drag-drop, split stacks, containers beyond the chapel, legacy HUD restyle |
| CRAFT-01 | Data-driven recipe registry/cache | CRAFT | L | **Done** | ITEM-01 | 103/103; 18 recipes, matching/validation, ÉTABLI 3×3, drag/drop, split, portable 2×2, shared book, place-table loop + HUD consumption fix; ADR-0042 |
| CRAFT-02 | Per-furnace persistent state | CRAFT | M | **Done** | CRAFT-01 | 102/102; per-voxel `FItemFurnaceState` map (independent cooking, break drops), World.dat v7 with v6 migration; restore screenshot; ADR-0044 |
| LOOT-01 | Loot tables with context + XP pipeline | LOOT | L | **Later** | ITEM-01, COMBAT-03 | Gap register §10 |
| LOOT-02 | Chapel container interaction + persisted looted state | LOOT | M | **Done** | POI-02 | ADR-0032; Reliquary PIE 2026-12-12 |
| SAVE-01 | Save v2: world/chunks/records/player/POI | SAVE | XL | **Done** | ENT-03, POI-02 | Gap register §12, ADR-0026/0027 |
| SAVE-02 | Async snapshot encode + atomic replacement | SAVE | L | **Later** | SAVE-01 | Gap register §12 |
| LIGHT-01 | Torch/fuel budget + first generator/powered light | LIGHT | L | **Done** | - | ADR-0031; generator/lamp v1 + PIE evidence 2026-12-12; `light-and-power.md` |
| UI-01 | HUD restyle + damage vignette/death screen | UI | M | **Done** | COMBAT-05 | Native hotbar/reticle/block tooltip, icon set, count/drag/split/held/click selection, damage vignette/death screen, no health bar (D10), 21:9/4:3 layout checks; follow-ups UI-01i; `design/ui/ui-direction.md` |
| UI-01h | Native reticle + block tooltip; retire WB_HUD | UI | M | **Done** | UI-01g | 107/107; 4px dot, 120ms dwell/150ms fade, icon/name/durability, WB_HUD at opacity 0; ADR-0047 |
| UI-01i | HUD follow-ups: crosshair fade, subtitles, light/fuel arc | UI | S | **Done** (arc deferred) | UI-01h | 118/118; crosshair fades after 3 s without an interactable/panels; native subtitles for mobs, Angel and pickups; light/fuel arc deferred until a handheld fuel item exists; `audio-01` evidence |
| UI-01j | Retire WB_HUD/WB_QuickSlots + native C++ placement | UI | M | **Done** | UI-01h | 109/109; HUD nodes/variables removed, assets deleted, RMB C++ placement, place-table panel; ADR-0048 |
| UI-01k | Themed native UI kit: panels, buttons, controls, glyphs | UI | M | **Done** | UI-01j | 109/109; framed panels, close/craft glyphs, themed sliders/checks/combos/scrollbars/progress, main-menu accent rails; 16:9/21:9/4:3 screenshots; ADR-0049 |
| UI-01l | Authored nine-slice steel panel skins | UI | M | **Done** | UI-01k | 110/110; Gemini steel/sodium panels + button plaque -> 512 px slim/heavy skins with normalized UV margins, applied to panels and action buttons; 16:9/21:9/4:3 screenshots; `ui-01l` evidence |
| UI-01m | New World creation screen: hero banner + live seed readout | UI | M | **Done** | UI-01l | 110/110; 3:1 Gemini banner, 680 px panel, seed card, randomize button, plaque actions; `ui-01m-new-world.png` |
| UI-01n | Themed combo-box popup | UI | S | **Done** | UI-01k | 110/110; dark table rows, sodium hover/selection, themed scrollbar; `ui-01n-settings-dropdown.png` |
| UI-01p | Rebindable, persistent gameplay input (movement, jump/mine/place, hotkeys) | UI/INPUT | M | **Done** | UI-01n | 116/116; 12 raw hotkeys work without Enhanced Input mappings; movement/jump/mine/place remap `IMC_Default` and rebuild Enhanced Input; nineteen inputs rebindable with conflict swap, ÉCHAP cancel, reset, mouse capture for enhanced actions, persisted in `GameUserSettings.ini` and verified across processes; ADR-0051; `ui-01p` evidence |
| SURV-01 | Day/night ecology, Eye balance, blood HP overlay, low-stamina breath | GAMEPLAY/UI | M | **Done** | UI-01n | 115/115; Rock/Spider day-neutral, Eye night-only + 1.5 damage + no-lock test, blood screen, procedural breath; ADR-0050; `ui-01o` evidence |
| UI-02 | Inventory/crafting UI on view models | UI | L | **Later** | ITEM-02 | UI rules |
| UI-02a | Live 9-slot inventory + Angel threat rim | UI | M | **Done** | UI-01a | ADR-0033; PIE 2026-12-12 |
| UI-01b | Quick-slot stack counts (native overlay) | UI | S | **Done** | UI-01a | 101/101; `UQuickSlotCountOverlay` samples HUD image geometry, ×N for stacks 2+, skips future count widgets; screenshot |
| UI-01c | Inventory-screen drag/swap + right-click split | UI | M | **Done** | UI-01b | 101/101; `UInventorySlotWidget`, drag swap/merge, half-stack split, ghost; real Win32 screenshots |
| UI-01d | Held half-stack on the cursor | UI | M | **Done** | UI-01c | 101/101; right-click picks half, left places all, right places one, close returns held; real Win32 screenshots |
| UI-01e | Click-to-select quick slot + placement widget fix | UI | S | **Done** | UI-01c | 101/101; calls the HUD `SelectedSlotID` event; placement now reads `WB_QuickSlots`; real Win32 screenshot |
| UI-01f | Authored item and block icons | UI | M | **Done** | ITEM-01a | 105/105; 15 Gemini icons, `IconLibrary` runtime import, item/block lookup, galleries; ADR-0045 |
| UI-01g | Native quick-slot HUD + D10 bar removal | UI | M | **Done** | UI-01e | 106/106; 9×48px slots, sodium ring, counts, breathing, legacy WB_QuickSlots/UI_Horror hidden; ADR-0046 |
| AUDIO-01 | Audio direction + first SFX palette | AUDIO | M | **Done** | — | Procedural cue table + `UGameplayAudioSubsystem`; material breaks/places, footsteps, pickups, mobs, Angel, player hurt, UI; 118/118; ADR-0052 |
| PERF-01 | Fixed-route voxel benchmark before/after async | PERF | M | **In progress** | VOX-01 | VoxelBench; baseline + async A/B recorded 2026-12-12, final pass after VOX-04c |
| PERF-03 | Height-bounded chunk generation, meshing and light scans | PERF | S | **Done** | — | 84/84; focused PIE soak 2026-12-12; 0 empty/errors |
| PERF-04 | Standalone runtime benchmark (GT/RT/GPU/draws) | PERF | S | **Done** | — | `-VoxelBench*` standalone; 8.19 ms baseline, 500 draws; evidence `standalone-runtime-benchmark-2026-12-12.md` |
| PERF-05 | Static mobility for chunk meshes | PERF | S | **Rejected** | PERF-04 | RT 11.3 ms vs 7.6 ms in a paired run; do not re-apply without deterministic A/B |
| PERF-06 | Quality/Performance presets with TSR upscaling | PERF | M | **Done** | — | ADR-0034; Quality 8.53 ms → Performance 6.50 ms (−24 %); 85/85; UI screenshots |
| PERF-07 | DLSS 4.5 and FSR 4.1.2 upscalers in the settings | PERF | M | **Done** | — | ADR-0035; clean 1600×900 67 %: TSR 6.27, DLSS 6.22, FSR 6.09 ms; 1440p 67 %: 7.98 / 7.64 / 7.42; FSR patched; plugins optional |
| PERF-08 | 1440p native pass budget + resolution-aware default | PERF | S | **Done** | PERF-04 | Lumen 1.09 ms, shadows 0.67, volumetrics 0.71; first run ≥1440p defaults to Performance; 85/85 |
| PERF-09 | Native TAA option (cheaper AA than TSR) | PERF | S | **Done** | PERF-08 | 1440p native: TAA 9.85 ms / GPU 9.13 vs TSR 11.33 / 10.62 (−13 %); optional, more aliasing; 85/85 |
| PERF-10 | DLSS Frame Generation (experimental) | PERF | M | **Done (off by default)** | PERF-07 | 67 %+FG 140 FPS presented at 143 Hz, base 14.3 ms; plugin disabled by default (2.8 ms overhead, no 1440p Lumen headroom); ADR-0036 |
| PERF-11 | Phase C UI/Slate and trace audit | PERF | S | **Done** | — | In-run A/B: UI+Slate 0.41 ms GT (<1.5 ms target), 0 GPU; trace throttles showed no gain and were reverted; `NoUI` bench flags |
| PERF-12 | 15-minute acceptance soak (standalone, frontline window) | PERF | S | **Done** | PERF-04 | 2026-12-12: 112,822 frames, avg 7.95/p95 9.99/p99 11.02; 2026-12-13 revalidation after crafting: avg 8.28/p95 10.52/p99 11.58, 0 empty chunks; `acceptance-soak-15-min-2026-12-13.md` |
| QA-03 | CI pipeline: build + automation suite | QA | M | **Later** | — | Risk R8 |
| QA-04 | Automated PIE scenario runner | QA | L | **Later** | — | EngineWire scripts |
| TECH-01 | Replace `LogTemp` in touched production files | ARCH | M | **Later** | — | Audit item 44 |

### P2 — M3/M4

| ID | Item | Epic | Size | Status | Depends | Source |
|---|---|---|---|---|---|---|
| VOX-06 | 192-block world height migration | VOX | XL | **Later** | VOX-04 | `voxel-performance-plan.md` |
| POI-03 | Structure pools + deterministic placement | POI | XL | **Later** | POI-02 | Gap register §13 |
| CAM-01 | Powered cameras + operator | CAM | XL | **Later** | LIGHT-01 | game concept |
| COLONY-01 | NPC schedules/jobs/recruitment | COLONY | XL | **Later** | POI-03 | `npc-colony.md` |
| LIGHT-02a | Battery backup (charge/discharge) | LIGHT | M | **Done** | LIGHT-01 | 98/98; 600 s capacity, 5 s/s charge, 1 s/s backup draw, generator-or-battery lamp power; no persistence yet |
| LIGHT-02b | Cable power network (6-neighbour flood fill) | LIGHT | M | **Done** | LIGHT-02a | 98/98 + standalone generator→cables→lamp→battery report; battery backup through the network validated |
| LIGHT-02c | Battery persistence (save v4) | LIGHT | S | **Done** | LIGHT-02a | 98/98; battery voxel+charge in World.dat v4, v1–v3 readable, clamps |
| LIGHT-02d | Battery charge indicator | LIGHT | S | **Done** | LIGHT-02a | 98/98; pooled cyan halo while charge > 0, refreshed on 0↔positive transitions; clear PIE capture remains |
| LIGHT-02e | EU accounting, source priority, circuit shedding | LIGHT | M | **Done** | LIGHT-02b/c/d | 98/98 + standalone 5-lamp shed run (`powered=3 shed=2 discharge=3.0`), purge 0; ADR-0041 |
| LIGHT-02 | Power shedding/generator/battery loop | LIGHT | L | **Next** (soak) | LIGHT-02b/c/d/e | Multi-circuit soak; per-circuit meters are future polish |
| AI-04 | Multi-observer/last-seen Angel behavior | AI | L | **Later** | AI-02 | `weeping-angels.md` |
| PERF-02 | Mob LODs + dithered fade | PERF | M | **Later** | — | `p1-remaining-plan.md` |
| AUDIO-02 | Ambience, Angel cues, music | AUDIO | L | **Done v1** (music later) | AUDIO-01 | 118/118; day/night/underground procedural beds, Angel stone-grind, mob vocals; authored music/SFX remain |
| UI-03 | Accessibility: remap, text scale, colorblind | UI | M | **Done** | UI-01 | 118/118; 19 inputs rebindable and persisted; Slate scale applied live (85–130 %); colourblind-safe damage/cue colours; subtitles toggle/size live; ADR-0052; `audio-01` evidence |
| LOCAL-01 | String tables + localization pass | RELEASE | M | **Later** | UI-02 | Localization rules |

### P3 — Release / post-alpha

| ID | Item | Epic | Size | Status | Depends | Source |
|---|---|---|---|---|---|---|
| SAVE-03 | Schema migrations + corruption recovery | SAVE | L | **Later** | SAVE-02 | Gap register §12 |
| QA-05 | Performance regression gate in CI | QA | M | **Later** | QA-03, PERF-01 | Risk R3 |
| QA-06 | Repro/close: loading near a placed crafting table logged two `InteractWithTargetBlock` calls and auto-opened `ETABLI` once in a 21:9 bench run | QA | S | **Later** | UI-01k | Observed 2026-12-13; did not reproduce at 4:3 |
| RELEASE-01 | Release checklist + certification | RELEASE | L | **Later** | M4 | `/release-checklist` |
| RELEASE-02 | Store page, build pipeline, launch checklist | RELEASE | L | **Later** | RELEASE-01 | `/launch-checklist` |
| CONTENT-02 | Biome/POI content complete | CONTENT | XL | **Later** | POI-03 | M4 |
| CONTENT-03 | Angel Source boss objective | CONTENT | L | **Later** | AI-02 | `weeping-angels.md` |
| MULTI-01 | Replication/GAS prediction audit | SIM | XL | **Later** | — | ADR-0023 limitation |

---

## 5. Acceptance Detail For The Next Items

### AI-01 — Angel PIE validation (Done 2026-12-12)

- Validated at night in `Lvl_FirstPersonTest`: `DORMANT` on spawn, `STALK` when unobserved,
  `STATUE` with `is_observed()` true after the 0.15 s latch, `ATTACK` with player HP 0 on
  contact, and `BREACH` with a Stone block removed after 5 s.
- Two runtime bugs fixed: `DayNight` is re-resolved while missing, and
  `HasLineOfSightTo()` now returns true only when nothing blocks the trace.
- Evidence: `production/evidence/ai-01-angel-pie-2026-12-12.md`.
- Remaining: authored nest placement (`POI-02`/`SPWN-02`) and convergence (`AI-02`).

### CONTENT-01 — Blueprint CDO cleanup (Done 2026-12-12)

- `AMobCharacter::PostCDOCompiled` re-derives `MobDefinition` from `MobType` on every Blueprint
  compile; all nine Blueprints under `/Game/Blueprints/Mobs` compiled together (0 failed).
- The legacy `BP_Mob_Skeleton` serialized `MobType = 5` was corrected to EyeElemental and saved.
- Runtime `InitializeMob` and the inspector now agree without a per-asset manual pass.

### POI-01 — First POI + Angel nest brief (Done 2026-12-12)

- Brief: `design/levels/poi-01-abandoned-chapel.md` (32×32 chapel, spire landmark, two nest
  anchors, loot/evidence, `FPOIInstance` save state, acceptance shots).
- It is the input to `POI-02`; no POI geometry is implemented yet.

### POI-02 / SPWN-02 — Chapel index and Angel nest (Done 2026-12-12)

- `LamplighterPOI::BuildLayout` is deterministic and value-only; the chapel pad, walls, spire,
  crypt, containers and two anchors are produced from the seed + samplers.
- Placement rejects steep corners, insufficient depth and over-height landmarks.
- `AWorldGenerator::StampPOIInChunk` runs before `LoadChunkDelta`; player edits win.
- `UPOIWorldSubsystem` indexes the pad by chunk and exposes location/chunk queries.
- The chapel nest spawns two persistent Angels with `NestId`/`POIRegion`; death lowers
  `AngelNestRemaining`; the nest never respawns once cleared.
- `FEntityRecord` v2 and `World.dat` v2 round-trip the nest membership and POI record.
- PIE evidence: `production/evidence/poi-02-spwn-02-pie-2026-12-12.md`.
- Remaining: other POI families, looted-container gameplay, convergence (`AI-02`).

### AI-02 — Chapel nest + nightly convergence (Done v1, 2026-12-12)

- Chapel nest: two persistent Angels, `NestId`/`POIRegion`, death lowers `AngelNestRemaining`,
  zero clears permanently (POI-02/SPWN-02).
- Convergence: on the day→night transition, spawn `clamp(1 + DayCount/3, 1, 6)` non-persistent
  Angels tagged `Convergence` at 36–80 blocks on a dark valid floor in an entity-ticking chunk.
- Tag counting prevents duplicate waves across reloads.
- Evidence: `production/evidence/ai-02-convergence-2026-12-12.md`.
- Remaining (AI-02b): base-path corridor, multi-nest ecology, full 250-block convergence.

### COMBAT-03 — Typed damage context (Done 2026-12-12)

- `EDamageType` + `FDamageContext` shared by player and mobs; legacy APIs forward as `Generic`.
- Armor applies to Generic/Melee/Projectile/Explosion/Contact/Magic; Fire/Fall/Poison/Drowning
  bypass it.
- Poison/Drowning floor at 1 HP; every other type can kill.
- Call sites typed: player melee, mob melee, projectile, creeper, eye beam, sunlight.
- ADR-0028; tests `Lamplighter.Combat.DamageTypeRules`, `Lamplighter.Combat.PlayerDamageContext`.
- Remaining: COMBAT-04 status effects and COMBAT-06 cues.

### UI-01a — Combat damage vignette + death screen (Done 2026-12-12)

- `UCombatFeedbackWidget` is a native `UUserWidget` created by `AGameplayPlayerController`
  and added at Z-order 10000. The full-screen slot comes from `AddToViewport`; do not call
  `SetPositionInViewport`/`SetDesiredSizeInViewport` afterwards (they collapse the slot).
- Vitals binding retries every 0.5 s and self-heals in `NativeTick`, so the widget works
  whether it is created before or after possession.
- Damage flash: `clamp(DamageAmount / 6, 0.18, 0.72)`, decayed over 1.2 s; low-health pulse at
  or below 25%, suppressed while dead.
- Death panel: `SIGNAL LOST` / `YOU DIED` / `Respawning...` (or `The dark keeps you.` when
  `bAutoRespawn` is false); hidden again when health becomes positive.
- No UI-owned gameplay state; the widget tree is C++-only.
- PIE evidence with screenshots: `production/evidence/ui-01-combat-feedback-2026-12-12.md`.
- Remaining for UI-01: HUD restyle; COMBAT-06 cues are a separate card.

### COMBAT-05 — Unified death pipeline (Done 2026-12-12)

- `UDeathPipelineSubsystem` (world subsystem) exposes `FDeathEvent` through a Blueprint
  delegate and a native multicast: victim, killer, `EDamageType`, player flag, location, time.
- `UPlayerVitalSystem::HandleDeath` and `AMobCharacter::HandleDeath` report exactly once after
  their alive→dead transition; `bIsAlive` guards duplicates.
- Pending `FDamageContext`/damage type is captured while GAS resolves, so the health callback
  keeps attribution; `Kill()` reports `Generic`.
- Despawn never calls `HandleDeath`, so it cannot report a death or produce loot/XP.
- Additive: `OnPlayerDied`/`OnMobDied` still work; `AGameplayPlayerController::GetDeathPipeline()`
  exposes the subsystem for future kill counters/quests.
- Tests: `Lamplighter.Combat.DeathPipelineMob`, `.DeathPipelinePlayer`; PIE evidence
  `production/evidence/combat-05-death-pipeline-2026-12-12.md`; suite 70/70.
- ADR: `Docs/architecture/adr-0029-death-pipeline.md`.
- Remaining: persisted kill statistics and kill-feed UI.

### COMBAT-06 — Combat cues (Done v1, 2026-12-12)

- `LamplighterCombat::MakeCueSpec` maps `EDamageType` (plus lethal) to colour, shake, light
  radius/intensity, impact scale and procedural sound pitch/volume.
- `UCombatCueSubsystem` spawns a 0.2 s `AHitCueActor` (point light + emissive core) and a
  synthesised 0.16 s thump; cosmetic only, no-op on dedicated servers.
- `UCombatCameraShake` (`ULegacyCameraShake`) is started by the controller on
  `OnPlayerDamaged`, scaled by `UGameSettingsSubsystem::GetCameraShake()`.
- `UCombatFeedbackWidget` binds `OnPlayerDamaged` (type-coloured vignette) and
  `OnPlayerMeleeHit` (0.28 s rotated cross marker); gameplay never calls the widget.
- Tests: `Lamplighter.Combat.CueRules`, `.ImpactCueSpawnsActor`, `.HitMarkerEvent`; PIE
  evidence `production/evidence/combat-06-cues-2026-12-12.md`; suite 73/73.
- ADR: `Docs/architecture/adr-0030-combat-cues.md`.
- Remaining: final authored VFX/SFX (`AUDIO-01`/art), replication/pooling, respawn cue.

### LIGHT-01 — Generator, fuel and powered lamp (Done v1, 2026-12-12)

- New solid blocks: `Generator` (28) and `Electric_Lamp` (29); fallback textures + quick-slot
  names until authored data rows.
- One active generator (last placed). Consumes a Coal Ore block in its 3×3×3 neighbourhood every
  `GeneratorBurnSeconds` (80 s default); coal removal is silent and saved in the chunk.
- Lamp powered within 8 Chebyshev blocks. `GetPowerLightAt` returns `max(0, 15 - distance)`;
  `VoxelLightQuery::CalculateLightLevel` includes it, so mob spawning and the Angel gate respect
  powered lamps. Unpowered lamps contribute 0.
- Render pool lights powered lamps above the solid block top (sodium, wider than a torch).
- Playtest kit: `GivePowerKit` / `mdw.Power.GiveKit`; temporary until ITEM-01.
- Tests: `Lamplighter.Power.Rules`; PIE evidence
  `production/evidence/light-01-powered-lamp-2026-12-12.md`; suite 74/74.
- ADR: `Docs/architecture/adr-0031-light-power-v1.md`.
- Remaining: cables, battery, EU accounting, multiple circuits/shedding, crafting acquisition,
  authored art/data rows.

### LOOT-02 — Chapel container loot (Done 2026-12-12)

- Authored `FPOIContainerSpec` contents: Reliquary (Diamond Ore 1, Diamond Block 2), CandleCache
  (Torch 6), VestryDesk (Iron Ore 1), Journal (evidence → 10 XP).
- `InteractWithTargetBlock` handles Barrel (20) and calls
  `UPOIWorldSubsystem::TryLootContainerAtVoxel`; stacks go to quick slots, overflow becomes
  pickups, and `FPOIInstance::LootedContainers` makes the loot one-time.
- `OnPOIContainerLooted(ContainerId, ItemCount)` is the future HUD/container-panel hook.
- Tests: `Lamplighter.POI.ContainerLookup`; PIE evidence
  `production/evidence/loot-01-container-2026-12-12.md`; suite 76/76.
- ADR: `Docs/architecture/adr-0032-poi-container-loot.md`.
- Remaining: container UI, per-stack take/leave, ITEM-01 item registry/ingots/tools, readable
  notes, opened-container visual.

### UI-02a — Live inventory + threat rim (Done 2026-12-12)

- `UInventoryWidget` replaced the 36-slot placeholder with the nine real quick slots, icons,
  counts, selected ring/name and a text vitals/XP summary. It reads the quick-slot facade and
  `UPlayerVitalSystem`; it owns no state and refreshes every 0.25 s while open.
- The world is not paused. An Angel within 15 blocks drives a 6 px warm rim pulsing at 0.8 Hz;
  `ThreatRules` is pure and tested.
- Tests: `Lamplighter.UI.ThreatRules`; PIE evidence
  `production/evidence/ui-02-inventory-2026-12-12.md`; suite 77/77.
- ADR: `Docs/architecture/adr-0033-inventory-ui-v1.md`.
- Remaining: drag/drop, split/take, crafting tab, ITEM-01/ITEM-02 view model, audio/desaturation
  threat cues, HUD restyle of the legacy Blueprint bar.

### VOX-03b — Pure snapshot mesher + async publication (Done v1 2026-12-12)

- `FVoxelMesher` re-expresses the legacy mesher over `FVoxelChunkSnapshot`; parity test
  `Lamplighter.Voxel.MesherParity` compares all buffers on a synthetic chunk.
- `BuildMeshSnapshot` captures padded X/Y border, texture/transparency/isotropy tables and biome
  blend weights; `ApplyMeshResult` rejects stale revisions.
- `mdw.Voxel.SnapshotMesher` (sync, default 0) and `mdw.Voxel.AsyncSnapshotMesh` (worker for new
  chunks, default 0); PIE async run had no errors and rendered correctly.
- Evidence: `production/evidence/vox-03b-async-mesh-2026-12-12.md`; suite 79/79.
- Remaining: UE::Tasks/cancellation/priorities, async player-edit remesh, VoxelBench before/after,
  default enablement, worker generation (VOX-04).

### VOX-03a — Immutable chunk snapshots (Done 2026-12-12)

- `FVoxelChunkSnapshot` copies blocks, heightmap, metadata, coord/height/scale, modification flag
  and `DataRevision`; no UObject references.
- `AChunkActor::CaptureSnapshot` / `ApplySnapshot`; `DataRevision` advances on `SetBlock`,
  `SetBlockWithMeta` and `ApplyPendingData`, and an older snapshot is rejected.
- Test: `Lamplighter.Voxel.SnapshotRevision`; suite 78/78.
- Next: VOX-04 worker generation, cancellation and a VoxelBench before/after.

### VOX-01 / VOX-02 - Paletted storage + heightmaps

- Section storage supports direct, paletted, and packed representations with stable IDs.
- Heightmaps match full column scans on generated and edited chunks (VOX-02, 2026-12-12):
  `SetBlock`/`SetBlockWithMeta` maintain the column incrementally, `ApplyPendingData` rebuilds,
  `GetHeightAt`/`GetHeightAtVoxel` expose it, and the spawner starts at the heightmap.
- PIE evidence: `production/evidence/vox-02-heightmap-2026-12-12.md`; test
  `Lamplighter.Voxel.HeightMap`.
- Remaining: persisted heightmaps, legacy `FChunkData` alignment, 192-height migration (VOX-06).
- Round-trip and boundary tests pass; no Game Thread behavior change until VOX-03.

### VOX-03 — Snapshot/publication

- Worker output carries a chunk revision; stale results are discarded.
- Publication is atomic on the Game Thread; cancellation is tested.
- No UObject pointers cross the worker boundary.

### ENT-03 — Record spatial index (Done 2026-12-12)

- `UEntityRecordSubsystem` maintains `TMap<FChunkCoord, TSet<uint64>> RecordsByChunk`.
- Activation visits only chunks that hold records; candidates are sorted by entity id before
  the per-pass budget is applied.
- Queries: `GetRecordCountInChunk`, `GetRecordsInChunk`, `GetRecordChunk`.
- `Lamplighter.Entities.SpatialIndex` covers register, move, remove, clear, and chunk queries.

### SAVE-01 — Save v2 (Done except POI state, 2026-12-12)

- `World.dat` (version 1, atomic replace) stores world name/seed, player transform, health,
  stamina, armor, XP/level, tool tier, time/day/weather, and 9 quick slots.
- Chunks and `Entities.dat` keep their own versioned files.
- Continue selects the newest valid world and restores the authored name/seed.
- Corrupt files are rejected as a whole and fall back to a fresh world.
- ADR: `Docs/architecture/adr-0026-world-save-v2.md`; tests: `Lamplighter.Save.*`.
- Remaining: POI instance section once `POI-02` exists; async encode is `SAVE-02`.

### COMBAT-03 / COMBAT-05 — Damage types + death pipeline (Done 2026-12-12)

- Damage carries category, instigator, and source.
- Armor/immunity/status interactions are explicit per category.
- Player and mob death share one observable pipeline; loot/XP only on death, not despawn.
- Typed damage is ADR-0028; the shared event is ADR-0029.

---

## 6. Explicitly Deferred

These are not backlog items until a GDD/ADR approves them: redstone, fluids, dimensions,
enchantments, feature-complete bestiary, villages/raids/advancements, Minecraft networking/UI/
serialization, multiplayer co-op, and a 192-height migration before the async pipeline.

---

## 7. Review Rules

- Review this backlog at the start of every sprint and at every milestone gate.
- Move items, do not duplicate them; the gap register holds technical detail.
- A `Done` item needs: code, test/evidence, doc update, and no P0/P1 regression.
- If an item blocks two milestones, split it.
- Keep P0/P1 items small enough to finish inside one sprint; otherwise split.
