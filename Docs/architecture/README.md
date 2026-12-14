# Architecture Decision Records

Binding technical decisions for Lamplighter. Each ADR records the context, the decision,
the alternatives that were rejected and why, and how the decision will be validated.

Format: `adr-NNNN-short-slug.md`, four-digit, never renumbered. An ADR is immutable once
`Accepted`; a reversal is a new ADR with `Supersedes` / `Superseded by` in the Status field.

## Index

| ADR | Title | Status | Date |
| --- | --- | --- | --- |
| [0001](adr-0001-lumen-mandatory.md) | Lumen is mandatory on every quality level | Accepted | 2026-11-09 |
| [0002](adr-0002-generated-vs-player-voxel-writes.md) | Generated voxel writes are not player edits | Accepted | 2026-11-09 |
| [0003](adr-0003-block-crack-overlay-driver.md) | Block crack overlay is driven by the Blueprint mining timer | Accepted | 2026-11-10 |
| [0004](adr-0004-render-policy.md) | Rendering policy: ray tracing, Nanite scope, Substrate | Accepted | 2026-11-10 |
| [0005](adr-0005-combat-architecture.md) | Combat and ability architecture: custom action layer with GAS-ready contract | Accepted (stats amended by 0023) | 2026-11-10 |
| [0006](adr-0006-equipment-presentation.md) | Equipment presentation: static-mesh tools on sockets, skeletal arms | Accepted | 2026-11-10 |
| [0007](adr-0007-tools-data-model.md) | Tools and weapons data model: DT_Tools replaces hardcoded values | Accepted | 2026-11-10 |
| [0008](adr-0008-blender-pipeline.md) | Blender to Unreal asset pipeline | Accepted | 2026-11-10 |
| [0009](adr-0009-mob-behavior-architecture.md) | Mob behavior architecture: C++ base, Blueprint content, StateTree decisions | Accepted | 2026-11-10 |
| [0010](adr-0010-mob-skeletons.md) | Mob skeletons and animation sharing | Accepted | 2026-11-10 |
| [0011](adr-0011-data-oriented-chunk-store.md) | Paletted voxel sections and asynchronous chunk pipeline | Proposed | 2026-11-10 |
| [0012](adr-0012-off-thread-meshing-pipeline.md) | Off-thread meshing pipeline | Superseded by 0011 | 2026-11-11 |
| [0013](adr-0013-custom-scene-proxy.md) | Custom scene proxy with pooled RHI buffers | Proposed | 2026-11-11 |
| [0014](adr-0014-terrain-material-split.md) | Terrain material split (Opaque / Cutout / Translucent) | Proposed | 2026-11-11 |
| [0015](adr-0015-greedy-meshing-baked-ao.md) | Greedy meshing with baked ambient occlusion | Proposed | 2026-11-11 |
| [0016](adr-0016-weather-system.md) | Weather & Day/Night system architecture | Accepted | 2026-11-11 |
| [0017](adr-0017-weather-assets.md) | Weather Niagara and Post-Process Material Assets | Accepted | 2026-11-11 |
| [0018](adr-0018-viewmodel-system.md) | First-person viewmodel and tool equipment system | Accepted | 2026-11-11 |
| [0019](adr-0019-mob-blueprint-architecture.md) | Mob Blueprint architecture: C++ base, Blueprint content, StateTree decisions | Accepted | 2026-11-11 |
| [0020](adr-0020-deterministic-multicore-simulation.md) | Deterministic multicore simulation | Accepted | 2026-12-07 |
| [0021](adr-0021-weeping-angel-component.md) | Weeping Angel behavior component | Accepted | 2026-12-08 |
| [0022](adr-0022-entity-records-activation.md) | Entity records and chunk activation | Accepted | 2026-12-08 |
| [0023](adr-0023-gas-character-stats.md) | GAS-based character stats and damage | Accepted | 2026-12-08 |
| [0024](adr-0024-celestial-vault-sky.md) | Celestial Vault as the sky and time-of-day authority | Accepted | 2026-12-07 |
| [0025](adr-0025-mob-persistence-soft-despawn.md) | Mob persistence and Minecraft-style soft despawn | Accepted | 2026-12-08 |
| [0026](adr-0026-world-save-v2.md) | Versioned world save v2 (player, time, weather, inventory) | Accepted | 2026-12-12 |
| [0027](adr-0027-region-poi-chapel.md) | Region-grid POIs, deterministic chapel layout, and nest records | Accepted | 2026-12-12 |
| [0028](adr-0028-typed-damage.md) | Typed damage context and per-category mitigation | Accepted | 2026-12-12 |
| [0029](adr-0029-death-pipeline.md) | One observable death pipeline for the player and mobs | Accepted | 2026-12-12 |
| [0030](adr-0030-combat-cues.md) | Combat cues are a data-driven, asset-free presentation layer | Accepted | 2026-12-12 |
| [0031](adr-0031-light-power-v1.md) | LIGHT-01: block-native generator and lamp with a local power field | Accepted | 2026-12-12 |
| [0032](adr-0032-poi-container-loot.md) | POI container loot v1: authored contents and persisted looted ids | Accepted | 2026-12-12 |
| [0033](adr-0033-inventory-ui-v1.md) | Inventory v1 reads the quick-slot facade; threat rim is a pure rule | Accepted | 2026-12-12 |
| [0034](adr-0034-render-presets-tsr.md) | Render presets, TSR default and TAA option | Accepted | 2026-12-12 |
| [0035](adr-0035-dlss-fsr-upscalers.md) | DLSS 4.5 and FSR 4.1.2 as optional upscalers | Accepted | 2026-12-12 |
| [0036](adr-0036-dlss-frame-generation.md) | DLSS Frame Generation (experimental, off by default) | Accepted | 2026-12-12 |
| [0037](adr-0037-worker-terrain-generation.md) | Worker terrain generation with Game-Thread publication | Accepted | 2026-12-12 |
| [0038](adr-0038-greedy-collision-mesh.md) | Dedicated greedy collision mesh for voxel chunks | Accepted | 2026-12-12 |
| [0039](adr-0039-worker-light-sources.md) | Worker-extracted light sources and cached light queries | Accepted | 2026-12-12 |
| [0040](adr-0040-item-ids-registry.md) | Stable item IDs, JSON item registry and save v3 | Accepted | 2026-12-12 |
| [0041](adr-0041-light-eu-shedding.md) | EU accounting with generator-first priority and deterministic shedding | Accepted | 2026-12-12 |
| [0042](adr-0042-crafting-recipe-registry.md) | JSON crafting recipes matched by a trimmed-shape registry | Accepted | 2026-12-12 |
| [0043](adr-0043-furnace-save-v6.md) | World save v6 persists the single item furnace | Accepted | 2026-12-12 |
| [0044](adr-0044-per-voxel-furnaces.md) | Per-voxel furnace states and World.dat v7 | Accepted | 2026-12-13 |
| [0045](adr-0045-file-backed-ui-icons.md) | File-backed UI icons imported at runtime | Accepted | 2026-12-13 |
| [0046](adr-0046-native-hud-over-legacy-blueprint.md) | Native quick-slot HUD over the legacy Blueprint HUD | Accepted | 2026-12-13 |
| [0047](adr-0047-native-reticle-block-tooltip.md) | Native reticle and block tooltip replace WB_HUD | Accepted | 2026-12-13 |
| [0048](adr-0048-retire-legacy-hud.md) | Retire the legacy Blueprint HUD and move placement to C++ | Accepted | 2026-12-13 |
| [0049](adr-0049-shared-native-ui-kit.md) | Shared native UI kit for panels, buttons and controls | Accepted | 2026-12-13 |
| [0050](adr-0050-day-night-mob-ecology-and-feedback.md) | Day/night mob ecology and player condition feedback | Accepted | 2026-12-13 |
| [0051](adr-0051-persistent-rebindable-hotkeys.md) | Persistent rebindable gameplay input (raw and Enhanced) | Accepted | 2026-12-13 |
| [0052](adr-0052-feedback-and-accessibility-layer.md) | Procedural audio, subtitles and applied accessibility | Accepted | 2026-12-14 |

> ADR-0024 is the Celestial Vault decision. It was originally written with the duplicate number
> 0021; the Weeping Angel ADR keeps 0021, and the index preserves both decisions.

## Strategy documents

| Document | Purpose |
| --- | --- |
| [voxel-performance-plan.md](voxel-performance-plan.md) | Diagnosis, target architecture, lots and budgets for the voxel streaming rewrite |
| [minecraft-gap-register.md](minecraft-gap-register.md) | Dependency-ordered Minecraft system gaps, statuses, and non-ports |
| [minecraft-reference-porting-plan.md](minecraft-reference-porting-plan.md) | Workstreams, migration order, and exit criteria |
| [../../production/ROADMAP.md](../../production/ROADMAP.md) | Product phases, milestones, gates, and next sprints |
| [../../production/BACKLOG.md](../../production/BACKLOG.md) | Prioritized, executable work list |

## Planned ADRs

See §5 of the performance plan. Write each one **with** its lot, not before: an ADR that
describes unimplemented work drifts within a week.

## Template

```markdown
# ADR-NNNN: Title

## Status
Proposed | Accepted | Deprecated | Superseded by ADR-XXXX

## Date
YYYY-MM-DD

## Context
### Problem Statement
### Constraints
### Requirements

## Decision
### Architecture Diagram
### Key Interfaces

## Alternatives Considered

## Consequences
### Positive
### Negative
### Risks

## Performance Implications

## Migration Plan

## Validation Criteria

## Related Decisions
```

## Rules

- One decision per ADR. If you need the word "and" twice in the title, split it.
- Numbers need a source (measurement, formula, or an explicit "estimate — to be measured").
- Write the rejected alternatives. An ADR without alternatives is a changelog entry, not a decision.
- Update `Docs/SYSTEMS_REFERENCE.md` when a decision changes an implemented system.
