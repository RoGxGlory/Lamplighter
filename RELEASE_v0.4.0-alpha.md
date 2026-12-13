# 🎮 Lamplighter — v0.4.0-alpha Pre-Release

> **The Depths, Machines & Native UI Update**
>
> *A high-performance C++ Minecraft-inspired voxel sandbox built with Unreal Engine 5.8.*

---

## 📢 Welcome to the Fourth Pre-Release of Lamplighter!

**v0.1** proved the engine could stream, mesh, and simulate a voxel world at speed.

**v0.2** made that world feel like *terrain* instead of a grid, with biome cross-fade, atmospheric fog, and physical debris.

**v0.3** made the world *read* as a place you are not welcome in: mining feedback, the first art pass, and the Weeping Angel arriving as a sculpted predator.

**v0.4** is about making that world **survivable and legible**. The voxel engine now runs deeper and faster, combat and death are real systems, entities persist and despawn, crafting and power have their own machines, and the entire HUD and menu stack has been rebuilt in native C++ with authored steel-and-sodium art.

Everything below is implemented and playable in the **Windows x64 Shipping build** attached to this release.

---

## 📦 Packaged Build — Windows x64

The fourth pre-release is the first one shipped as a standalone executable, not just source.

| | |
|---|---|
| **Version** | `v0.4.0-alpha` |
| **Build** | `20261213` |
| **Configuration** | Shipping, Win64, cooked + staged + pak |
| **Launcher** | `Saved/Builds/v0.4.0-alpha/Windows/Lamplighter.exe` |
| **Archive** | `Saved/Builds/v0.4.0-alpha/Lamplighter-v0.4.0-alpha-Windows.zip` |
| **Installed size** | 820,329,681 bytes (≈ 0.76 GB, 80 files) |
| **Zip size** | 571,843,980 bytes (≈ 0.53 GB) |
| **Symbols** | `Saved/Builds/v0.4.0-alpha/Symbols/Lamplighter-Win64-Shipping.pdb` |

SHA-256:

```text
9690C13A05B4C7CACBAEA696A0D6A50A6E9865ECCD3C1B3902C9C1B97B44E7BC  Lamplighter.exe
FF7B07A15AC866FFF49EA85B545D763F1B469D06F1134B74B3B908A99D64231D  Lamplighter/Binaries/Win64/Lamplighter-Win64-Shipping.exe
519DDCEF31DC967B187BEDAFE23DECAE5546175FF60F76E14AF0DB212B86BFDD  Lamplighter-v0.4.0-alpha-Windows.zip
```

**Run:** unzip anywhere and launch `Lamplighter.exe`. No Unreal Engine install is required. The build is unsigned, so Windows SmartScreen may ask for confirmation. The VC++ x64 redistributable is staged under `Engine/Extras/Redist/en-us/` if the machine needs it.

**First launch:** the game opens on `Lvl_MainMenu` (`v0.4.0-alpha · build 20261213`), creates its shader cache, and writes saves to `%LOCALAPPDATA%\Lamplighter\Saved\SaveGames`.

**Verified:** packaged launch at 1600×900, New World screen opened with the authored banner and steel panels, `CRÉER LE MONDE` loaded `Lvl_FirstPersonTest`, and the voxel world rendered with the native hotbar. The refreshed artifact also stages `UI/Overlays/blood_overlay.png` for the HP screen. Screenshots: `production/evidence/release-v0.4-packaged-main-menu.png`, `release-v0.4-packaged-new-world.png`, `release-v0.4-packaged-gameplay.png`, `ui-01o-low-health-blood.png`.

**Reproduce:**

```bat
RunUAT.bat BuildCookRun ^
  -project="F:\Dev\MinecraftDeWish\Lamplighter.uproject" ^
  -noP4 -platform=Win64 -clientconfig=Shipping -serverconfig=Shipping ^
  -build -cook -stage -pak -prereqs -distribution ^
  -archive -archivedirectory="F:\Dev\MinecraftDeWish\Saved\Builds" ^
  -map="/Game/Maps/Lvl_MainMenu+/Game/FirstPerson/Lvl_FirstPersonTest" ^
  -utf8output -unattended -nopause
```

The build is intentionally not committed (≈ 1 GB); regenerate it with the command above.

---

## 🧱 Key Feature Highlights

### ⚔️ 1. GAS Combat, Typed Damage & the Death Pipeline

- **Gameplay Ability System** is now the shared stat and instant damage/healing authority for the player and every hostile mob (`ADR-0023`): one `UCharacterAttributeSet`, one damage route, no direct attribute mutation.
- **Typed damage and cues**: hit feedback is data-driven by damage type (`ADR-0030`), with camera shake, impact VFX/SFX, a damage vignette, low-health pulse and a full **death screen** with `SIGNAL LOST`.
- **Unified death events**: the player and mobs emit one `UDeathPipelineSubsystem` route, so kill counters, drops, respawn and UI observers stop disagreeing.
- **Angel threat rim**: the native inventory reads the nearest Angel and raises a bone/rust rim around the panel; the predator is now legible before it is visible.

### 🗿 2. Living Entities, Soft Despawn & the Angel

- **Entity records** with activation, chunk spatial index and persistence: mobs survive save/load and stop running when their cell is inactive.
- **Soft despawn and solo spawn distribution**: the world keeps a bounded population without deleting named/POI entities, and the first spawn pass distributes mobs around the player instead of stacking them.
- **Weeping Angel behavior**: quantum-lock observation, contact kill and nightly convergence toward the chapel, with the chapel nest persisted (`ADR-0026`/`0027`).
- **New Elementals**: Rock and Eye Elementals replace the old Zombie/Skeleton pair; Spider and Creeper remain in the registry. All share the GAS damage and death pipeline.

### 🧠 3. Deterministic Multicore Simulation Foundation

- `ADR-0020` fixed-step world simulation (20 Hz) with bounded catch-up, versioned Game Thread publication, and chunk domains for parallel work.
- Player vitals, day/night, mob spawning and mob updates run on decoupled periods rather than per-frame ticks.
- Still **shadow mode** for the most aggressive scheduling: the deterministic order is recorded and tested before it becomes authoritative.

### 🌍 4. A Deeper, Faster Voxel World

- **192-block-tall chunks**, height-bounded generation and edits, and maintained heightmaps for fast surface queries.
- **Async terrain generation** on workers, immutable chunk snapshots, opt-in async mesh publication, worker light extraction, and a dedicated greedy collision mesh.
- **Safe streaming spawn**: the pawn is held until the voxel ring publishes; no more falling through unloaded ground.
- **Streaming remesh budget** and snapshot mesher keep frame time bounded while the world grows.

### ⛏️ 5. Crafting, Furnaces, Containers & Conservation

- **18 data-driven recipes** (12 shaped + 6 shapeless) in `Config/Recipes.json`, with a native recipe registry (`ADR-0042`).
- **3×3 crafting table** and **2×2 portable hand crafting**, a shared recipe book with a live `TOUT` filter, drag/drop between inventory and grid, right-click split, held half-stacks and click-to-select quick slots.
- **Per-voxel furnaces** (`ADR-0044`): each furnace keeps its own ore, fuel, burn and cook state; the panel shows a real progress bar.
- **POI containers**: one-time chapel reliquary loot, per-stack `PRENDRE`, stack-aware persistence, and conservation tests covering containers and furnaces.
- **Item registry** with item IDs (save v3), item-aware pickups/drops, and the full authored item/block icon set.

### 💡 6. Power, Light & the Lamp Fantasy

- **Generator, coal fuel, powered lamps, cables and battery** with an EU accounting layer and circuit shedding when the budget is exceeded (`ADR-0041`).
- **Battery charge indicator** and per-battery charge persistence in the world save; circuits survive reload.
- Powered light is now a real resource loop, not a cosmetic prop.

### 🎨 7. Native UI, Steel Panels & Authored Art

- **Legacy widget HUD retired**: `WB_HUD`/`WB_QuickSlots` are deleted; placement moved to C++; the mouse wheel and number keys drive the native quick slots (`ADR-0048`).
- **Native hotbar, reticle and compact block tooltip**: 9×48 px slots, sodium ring, counts, 4 px dot with dwell/fade, icon/name/durability (`ADR-0046`/`0047`).
- **Authored item/block icons** (15 Gemini-generated, runtime PNG import) and **authored nine-slice steel/sodium panel skins** with normalized UV margins (`ADR-0045`/`0049`).
- **Themed panels and controls**: inventory, ÉTABLI, furnace, container, recipe book, pause, settings, combo popups and the New World screen all use the same steel language.
- **New World screen**: 3:1 dusk key-art banner, mode chip, name/seed fields, live seed readout, `ALÉATOIRE` randomizer and plaque actions.
- **No health bar** per design direction D10; vitals live in the inventory panel.

### 🌌 8. Sky, Weather, Render Presets & Upgraders

- **Celestial Vault sky** with the Milky Way, decoupled day/night and weather (`ADR-0028`); new worlds start at noon.
- **Render presets** (Quality native / Performance TSR 67 %) with a resolution-aware default: 1440p starts at Performance (`ADR-0034`).
- **TSR, TAA, DLSS 4.5 and FSR 4.1.2** selectable with mutual exclusion; **DLSS Frame Generation** implemented but **off by default** because the test display is 143 Hz and the latency doubles.
- Measured at 1600×900: ≈ 8.2 ms/frame (122 FPS); native 1440p TSR ≈ 11.33 ms, Performance ≈ 125 FPS, 50 % ≈ 142 FPS (≈ 6.3 GB peak VRAM).

### 🛠️ 9. Save v7, Stability & QA

- **World save v7**: world, player, time, weather, quick slots, per-voxel furnaces, containers, entity records/chunks and POI state, with versioned migration.
- **115 automation tests** (up from **51** at v0.3), covering voxel generation/boundaries, crafting/furnaces, conservation, vitals, inventory/slots, mob spawning, save/load, power, UI texture import and settings.- **Standalone benchmark, HUD A/B and 15-minute soak**: HUD costs +0.25 ms p50 / +0.47 ms p95 at 1440p; the soak run 1 passed at 8.63 / 11.93 / 16.35 ms p50/p95/p99 with save/continue.
- **CI** builds the editor and runs `Automation RunTests Lamplighter`; the packaged Shipping build is verified by launching it and loading a new world.

### 🩸 10. Survivability: Day/Night Ecology, Blood HP & Breath

- **Rock Elementals and Spiders are neutral during the day** and only hunt at night; Eye
  Elementals are night-only spawns. The spawn table drops from four types to three in daylight.
- **Eye Elemental beam damage is halved** from 3.0 to 1.5 and the damage path is covered by a
  no-lock regression test: movement mode and walk speed are unchanged while the beam ticks.
- **HP is shown with an authored blood screen**, not a bar: clean above 70% HP, heavy near zero,
  with a hit splash and a slow critical pulse. The texture is generated in Gemini and white-keyed
  to alpha.
- **Low stamina makes the player out of breath**: below 22% of the Blueprint sprint meter, a
  synthesized procedural breathing loop fades in (to 30% hysteresis), and fades out when the
  meter recovers. It stops on death.
- Runtime audit: day aggression `Rock=0, Spider=0`, night `Rock=1, Spider=1`, Eye spawn table
  `day=3 / night=4`, 23 natural night spawns in the 24–128 block band, a Rock hit for 5 HP,
  breath on at 5% and off at 100%. Evidence:
  `production/evidence/ui-01o-survivability-ecology-2026-12-13.md`.

---

## 🎮 Default Controls & Keybindings

| Action | Key / Input | Description |
|---|---|---|
| **Move** | `Z` `Q` `S` `D` | Forward / back / left / right (each direction rebindable) |
| **Look** | `Mouse` | First-person camera look |
| **Jump** | `Space` | Jump / swim up |
| **Mine / Attack** | `Left Mouse Button` | Mine the targeted voxel or strike a mob |
| **Place / Interact** | `Right Mouse Button` | Place the selected block, or open Crafting Table / Furnace / container |
| **Quick Slots 1–9** | `1`–`9` / `Scroll Wheel` | Select the active hotbar slot |
| **Inventory** | `E` | Open the inventory, 2×2 hand crafting and recipe book |
| **Close Panel** | `Tab` | Close the inventory / crafting / container panel |
| **Drop Item** | `A` | Drop from the active slot, or from the hovered slot in a panel |
| **Block Info** | `Hover Raycast` | Targeted block name and remaining durability |

The nineteen inputs above — **Move Forward/Back/Left/Right, Quick Slots 1–9, Inventory, Close Panel,
Drop Item, Jump, Mine and Place/Interact** — are rebindable in **Réglages → CONTRÔLES**. Click a
key chip, press the new key (or click, for movement/jump/mine/place), and the binding is applied
and written to `GameUserSettings.ini` immediately (ÉCHAP cancels; **RÉINITIALISER LES TOUCHES**
restores the defaults). Bindings survive a restart. The authored arrow-key movement alternatives
and gamepad mappings are preserved; look stays on its own input.

---

## 💻 Technical Requirements & Setup

### Packaged build

- **OS:** Windows 10/11 64-bit
- **GPU:** DirectX 12-capable, 6 GB VRAM recommended for 1080p Performance
- **RAM:** 8 GB minimum, 16 GB recommended
- **Disk:** ≈ 1 GB installed (≈ 0.54 GB zip)
- **Runtime:** VC++ 2015–2022 x64 (redistributable staged in the build)
- **Save data:** `%LOCALAPPDATA%\Lamplighter\Saved\SaveGames`

### Source build

- **Unreal Engine:** 5.8.2
- **Compiler:** Visual Studio 2022+ with MSVC v143+
- **Build system:** UBT / UBA
- **Editor target:** `LamplighterEditor` Win64 Development
- **Game target:** `Lamplighter` Win64 Development / Shipping

Quick start:

1. Right-click `Lamplighter.uproject` → **Generate Visual Studio project files**.
2. Open `Lamplighter.sln` and build `Development Editor | Win64`.
3. Open the project and press **Play**, or run the packaged `Lamplighter.exe`.

---

## 🗺️ Roadmap — Next 5 Weeks

### Week 1 — Liquids & world simulation
- [ ] Flowing water and lava with bounded cellular updates.
- [ ] Liquid-aware collision, swimming and drowning hooks.
- [ ] Save/load for liquid state and flow level.

### Week 2 — Sound & feedback
- [ ] Voxel footsteps, block-break impacts and placement thuds.
- [ ] Mob vocalisations and Angel stone-grind cue.
- [ ] Ambience beds for forest, chapel and underground.

### Week 3 — World variety
- [ ] Remaining biomes: Snowy Peaks, Swamps, Deep Oceans.
- [ ] More POI families and loot tables beyond the chapel reliquary.
- [ ] Ruin variants and decal kit.

### Week 4 — Accessibility & HUD follow-ups
- [ ] Input remapping, text scale and colorblind-safe critical indicators.
- [ ] Crosshair fade, light/fuel arc and subtitles (UI-01i).
- [ ] Manual 15-minute explore / encounter / loot / save route.

### Week 5 — Multiplayer groundwork & v0.5.0-beta
- [ ] Dedicated-server movement and chunk streaming groundwork.
- [ ] Async save (SAVE-02) and corruption fallback.
- [ ] Release candidate for **v0.5.0-beta**.

Carried over from v0.3: weather polish, full biome set, ruins/POI kits, liquids, sound and multiplayer.

---

## 🤖 Use of AI

AI has been used for documentation, code comments, implementation plans, and **2D UI art generation** (Gemini: item/block icons, steel panel skins, button plaque and the New World banner). Every generated image was processed, keyed/cropped, integrated into native UMG and validated in-engine by hand. All gameplay, engine, networking and tooling code was implemented by hand.

---

*Keep the light. Keep watch.*
