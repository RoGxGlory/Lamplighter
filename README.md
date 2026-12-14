# Lamplighter

A post-apocalyptic voxel survival game built on Unreal Engine 5 — a Minecraft-like
sandbox whose world is haunted by the Weeping Angels.

> **Status (v0.5.0-alpha, 2026-12-14).** The repository contains a **playable horror sandbox**
> (terrain, mining, crafting, furnaces, containers, mobs, GAS combat, vitals, day/night ecology,
> Angel nests and nightly convergence, native UI, procedural gameplay audio, subtitles, live
> accessibility and rebindable controls). The full horror campaign, powered cameras, the colony,
> liquids, the remaining biome/POI set and multiplayer remain designed but not implemented.
> Current plan: `production/ROADMAP.md` and `production/BACKLOG.md`; technical detail:
> `Docs/architecture/minecraft-gap-register.md`. Latest release:
> [v0.5.0-alpha](https://github.com/RoGxGlory/Lamplighter/releases/tag/0.5).

---

## 🌟 Overview

**Lamplighter** is a voxel engine featuring infinite procedural terrain generation, asynchronous chunk streaming, multi-tier tool progression, a dedicated **Baubles equipment system**, physical 3D item pickups with parabolic launch dropping, full **Patrix 32×32 PBR graphics** (Normal & Specular maps), dynamic quickslot opacity, daytime/nighttime environmental cycles, hostile mob AI with spider wall climbing and creeper explosions, and player vitals with XP progression.

The **target game** wraps that sandbox in a horror survival loop: you never sleep, you
carry your light with you, and the Angels can only move when they are unobserved and the
place is dark. Progress means delegating your gaze — torches, then fixed lighting, then
cameras on generators.

---

## 🚀 Key Feature Highlights

### 1. Infinite Procedural 3D Terrain & Chunk Streaming
- Multi-octave Perlin & Simplex noise combining continentalness, mountain erosion, and 3D cave carving.
- Infinite dynamic chunk loading around the player pawn with dirty mesh rebuild queues.
- Asynchronous collision and geometry baking via `UProceduralMeshComponent`.
- Chunk delta persistence saving and restoring player modifications to disk.

### 2. Full PBR Graphics & Patrix 32×32 Texture Pack
- **Voxel Terrain Shading (`M_Global`)**: Dual-UV procedural rendering (`UV0` face coordinates + `UV1.X` slice index) sampling 32×32 Texture2DArrays:
  - `Textures_Array`: Base Color.
  - `Normals_Array`: Tangent-space normal mapping for cracks, bevels, and depth.
  - `Specular_Array`: LabPBR mapping driving Roughness, Metallic, and Emissive channels.
- **High-Res Icons**: 32×32 Patrix item icons for all tools and voxel blocks.

### 3. Dual-Section Mesh Rendering & Non-Solid Block Physics
- **Solid Mesh**: Full physical and query collision (`QueryAndPhysics`) for opaque blocks (Stone, Dirt, Wood, Ores).
- **Non-Solid Mesh**: Query-only collision (`QueryOnly`, `ECC_Pawn` overlap) for walk-through blocks like **Torches**. Players walk smoothly through torches while line traces for targeting, inspecting, and breaking remain 100% responsive.

### 4. Dedicated Baubles Tool Equipment System
- Inspired by the Minecraft *Baubles* mod.
- Tools are equipped into dedicated slots (**Pickaxe**, **Shovel**, **Axe**, **Hoe**, **Sword**) rather than cluttering quickslots.
- **Automatic Best-Tool Selection**: When mining a block, the system automatically checks equipped tools in Baubles, applies the optimal mining speed multiplier, and consumes durability from that specific tool.
- Accessible via the **B** key (`IA_Baubles`).

### 5. Inventory, QuickSlots & Item Drop Mechanics
- **Dynamic QuickSlot Opacity**: Automatically toggles slot visibility in `WB_QuickSlots` (`opacity = 1.0` and `Visible` when filled; `opacity = 0.0` and `Hidden` when empty).
- **Contextual Drop Action (`IA_DropItem` / `A`)**:
  - Drops selected quickslot item during regular gameplay.
  - Drops the hovered inventory-slot item when an inventory panel is open. Container
    panels (chests, crates, barrels, backpacks) are **not implemented** — only the
    hover tracking and the inventory grid exist.
- **3D Physics Launch**: Items are launched forward 2.5 blocks (250 cm) with gravity, drag, and floor sweep collision.
- **Pickup Cooldown**: 1.2s delay prevents instant re-absorption while items are airborne.

### 6. Player Vitals, GAS Stats & Combat
- **GAS attributes**: health, stamina, armor, attack power, movement speed, damage/healing/poison
  meta attributes shared by the player and every enemy (ADR-0023).
- **Health**: 20.0 HP with natural regeneration; armor mitigation, stamina, burning/poison DOTs.
- **Melee combat**: left-click attack with reach, line of sight, sword/unarmed damage, knockback,
  cooldown, and controller-priority input consumption so mining does not trigger on a mob.
- **Death/respawn**: movement stops, timed respawn above the terrain at the death column.
- **XP Progression**: Minecraft-accurate leveling curve ($XP = 7 + Level \times 3$).
- **Physical XP Orbs**: Defeated mobs release glowing polyhedral XP orbs with physics bouncing, idle bobbing, and player magnet attraction.

### 7. Day/Night Cycle & Hostile Mob Ecosystem
- **Day/Night Cycle**: 20-minute continuous cycle (10 min day, 10 min night) with sun rotation and sky light modulation.
- **Hostile Mobs**:
  - **Zombie**: Melee pursuer, burns under direct daylight.
  - **Skeleton**: Ranged pursuer, burns under daylight, drops bone/arrow **block proxies** (no item registry yet — see `Docs/MOB_REGISTRY.md`).
  - **Spider**: Aggressive climber that scales vertical voxel walls to reach players.
  - **Creeper**: Silent stalker with fuse hiss countdown, detonating to damage players and carve craters out of the voxel terrain.
- **Spawner System**: solo spawns at independent random angles/distances around the player,
  physical floor validation, dark-area light band (< 7), torch avoidance, distance ring
  (24–128 m), 32-block/30 s soft despawn, hard despawn at 128 m.
- **Entity records**: stable ids, chunk activation/deactivation, and versioned `Entities.dat`
  persistence (ADR-0022, ADR-0025).

### 8. Interactive Crafting & Smelting
- Right-click interaction with **Crafting Tables** and **Furnaces** within proximity (4 blocks).
- Multi-fuel smelting recipes with burn time tracking (Coal, Charcoal, Logs, Planks).

### 9. Procedural Audio, Subtitles & Accessibility
- Every gameplay cue is **synthesised at runtime**: material block breaks/placements, footsteps,
  pickups, mob vocals, Angel stone-grind, player hurt and day/night/underground ambience.
- Native **subtitles** for important cues, with speaker labels and a live size setting.
- **Nineteen rebindable inputs**, including ZQSD movement, jump, mine and place; bindings persist
  in `GameUserSettings.ini`.
- Live **UI scale** (85–130 %), colourblind-safe critical cues, camera-shake scale, subtitle
  toggle/size and HUD-breathing control.
- Crosshair fades after 3 s without an interactable and while a panel is open.

---

## 📂 Documentation Directory

`Docs/` holds the **current reference documentation**: what the code does today. It is
being progressively superseded by `design/`, which holds the **target design** (game
concept, per-system GDDs, levels, balance).

| Document | Description |
|---|---|
| [Docs/GAME_DESIGN.md](Docs/GAME_DESIGN.md) | **Obsolete** — v0.1 sandbox mechanics inventory, kept for history |
| [Docs/SYSTEMS_REFERENCE.md](Docs/SYSTEMS_REFERENCE.md) | C++ subsystem API, class hierarchy, delegates, integration |
| [Docs/architecture/README.md](Docs/architecture/README.md) | ADR index (0001–0052) and strategy documents |
| [Docs/architecture/minecraft-gap-register.md](Docs/architecture/minecraft-gap-register.md) | Dependency-ordered Minecraft system gaps and statuses |
| [production/ROADMAP.md](production/ROADMAP.md) | Active milestones, gates, and next sprints |
| [production/BACKLOG.md](production/BACKLOG.md) | Prioritized executable work list |
| [Docs/BLOCK_REGISTRY.md](Docs/BLOCK_REGISTRY.md) | Block IDs, textures, hardness, tool affinities, implementation limits |
| [Docs/MOB_REGISTRY.md](Docs/MOB_REGISTRY.md) | Mob stats, AI state machines, loot (block proxies) |
| [Docs/TOOL_REGISTRY.md](Docs/TOOL_REGISTRY.md) | Tool tiers, durabilities, mining multipliers, combat damage |
| [RELEASE_v0.5.0-alpha.md](RELEASE_v0.5.0-alpha.md) | Current release notes (procedural audio, subtitles, accessibility, Windows Shipping build) |
| [RELEASE_v0.4.0-alpha.md](RELEASE_v0.4.0-alpha.md) | Archived v0.4 release notes (combat, entities, crafting, power, native UI) |
| [RELEASE_v0.3.0-alpha.md](RELEASE_v0.3.0-alpha.md) | Archived v0.3 release notes (crack overlay, UI kit, Angel statue) |
| [RELEASE_v0.2.0-alpha.md](RELEASE_v0.2.0-alpha.md) | Archived v0.2 release notes (biome blending, atmosphere, debris) |
| [PRE_RELEASE.md](PRE_RELEASE.md) | Archived v0.1 release notes |
| [design/](design/README.md) | Target design: `gdd/`, `narrative/`, `levels/`, `balance/` |
| [production/](production/README.md) | Sprints, milestones, releases, audits |
| [Docs/engine-reference/](Docs/engine-reference/) | Version-pinned Unreal API notes (5.7 snapshot; verify 5.8 against official docs) |

---

## 🛠️ Building & Requirements

- **Engine**: Unreal Engine 5.8
- **Modules**: `ProceduralMeshComponent`, `UMG`, `Slate`, `SlateCore`, `AIModule`, `NavigationSystem`, `EnhancedInput`, `GameplayAbilities`, `GameplayTasks`, `GameplayTags`, `CommonUI`, `CelestialVault`, `DaySequence`
- **Compiler**: Visual Studio 2022+ (MSVC toolchain)
- **Fast Build Configuration**: Pre-configured with Unreal Build Accelerator (UBA) local executor (`bAllowXGE = false` in `BuildConfiguration.xml`) for sub-5s incremental compiles.
