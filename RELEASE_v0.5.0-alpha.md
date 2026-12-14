# Lamplighter v0.5.0-alpha — Sound, Subtitles & Accessibility

**Release date:** 2026-12-14
**Previous release:** [v0.4.0-alpha](https://github.com/RoGxGlory/Lamplighter/releases/tag/0.4)
**Status:** Fifth pre-release, Windows x64 Shipping

---

## 📢 Welcome to the Fifth Pre-Release of Lamplighter!

v0.5 turns the silent world into a legible one. Every block break, footstep, mob and Angel cue is
now synthesised at runtime — no imported audio assets — and important sounds are subtitled.
Accessibility settings that previously only persisted are now applied live, the crosshair fades
when there is nothing to interact with, and all nineteen gameplay inputs (including ZQSD
movement) are rebindable and survive a restart.

This remains an **alpha**: the horror slice is playable, but liquids, world variety and
multiplayer are still ahead. The focus of this cut is feedback and access.

---

## 📦 Packaged Build — Windows x64

| | |
|---|---|
| **Version** | `v0.5.0-alpha` |
| **Build** | `20261214` |
| **Configuration** | Shipping, Win64, cooked + staged + pak |
| **Launcher** | `Saved/Builds/v0.5.0-alpha/Windows/Lamplighter.exe` |
| **Archive** | `Saved/Builds/v0.5.0-alpha/Lamplighter-v0.5.0-alpha-Windows.zip` |
| **Installed size** | 820,369,169 bytes (≈ 0.76 GB, 80 files) |
| **Zip size** | 571,860,620 bytes (≈ 0.53 GB) |
| **Symbols** | `Lamplighter-v0.5.0-alpha-Symbols.zip` |

SHA-256:

```text
9690C13A05B4C7CACBAEA696A0D6A50A6E9865ECCD3C1B3902C9C1B97B44E7BC  Lamplighter.exe
CF9206DBE120EB98E84CE743F562E54F2AC67D2F6A735E38E11EF9923318DEDF  Lamplighter/Binaries/Win64/Lamplighter-Win64-Shipping.exe
D8B4467BF21B9C54AC1C71BAA03D5C29B976429251ADEF921D6DF99631697675  Lamplighter-v0.5.0-alpha-Windows.zip
```

**Run:** unzip anywhere and launch `Lamplighter.exe`. No Unreal Engine install is required. The
build is unsigned, so Windows SmartScreen may ask for confirmation.

---

## 🔊 1. A World That Sounds Like It Exists

All gameplay audio is **procedurally synthesised** by `UGameplayAudioSubsystem`, so the build
ships no WAV files and the soundscape can be tuned in code and tests:

- **Block breaks** distinguish stone, wood, soft ground and glass.
- **Placement** has a material-specific thud, fired from the world's existing `OnBlockPlaced`
  delegate.
- **Footsteps** adapt to the block under the player and the walking speed; left and right feet get
  micro-variations.
- **Pickups** play a short two-tone blip.
- **Mobs** have groans, attack cries and death rattles; the Weeping Angel has a stone-grind breach
  cue.
- **Player damage** adds a short hurt layer under the existing combat thump.
- **Ambience beds** alternate between forest daylight, night wind and underground drips; the bed
  is chosen from the day/night clock and whether the player is below the surface.

The DSP is deterministic and testable: cue recipes, material mapping, footstep cadence, variant
pitch ranges and ambience selection all have automation coverage.

## 💬 2. Subtitles

A native `USubtitleWidget` listens to `USubtitleSubsystem`:

- bottom-centre, above the hotbar, with a speaker label in sodium and the line in bone;
- two-line wrapping on a dark scrim;
- important cues only — mob presence/death, Angel breach, pickups — so the screen does not fill
  with noise;
- respects the **Subtitles** toggle and **Subtitle size** setting immediately;
- survives the UI scale change and uses the same design tokens as the rest of the HUD.

## ♿ 3. Accessibility That Actually Applies

The 0.4 settings screen persisted these values but did not apply them. v0.5 wires them up:

- **UI text scale** (85–130 %) now changes Slate's live application scale; no restart.
- **Colourblind-safe critical indicators** remap the damage vignette and world impact flashes:
  red danger becomes orange/yellow, green success becomes teal, blue information becomes violet,
  with alpha preserved.
- **Camera shake**, **subtitle size**, **HUD breathing**, **motion blur**, **FOV** and the other
  authored settings remain live and persisted.
- **Nineteen inputs are rebindable**: movement forward/back/left/right, jump, mine, place, quick
  slots 1–9, inventory, close panel and drop item. Bindings swap on conflict, apply immediately and
  are written to `GameUserSettings.ini`; they survive a restart.
- The arrow-key movement alternates and the gamepad mappings are preserved.

## 🎯 4. Crosshair Fade

The 4 px reticle now fades out after **3 seconds without an interactable** (or immediately while a
panel is open), at the authored 120 ms ease. It uses the shared camera-ray helper instead of the
legacy cached target, so looking at the sky clears the reticle and the block tooltip together.

## 🧪 5. Verification

- **118/118 automation tests** green, including new procedural-audio and colour-indicator tests.
- **15-minute standalone soak** (1600×900, flat forest run, no mobs):
  **135,690 frames / 900.1 s**, avg **6.63 ms**, p50 **6.22**, p95 **9.20**, p99 **10.38**,
  max 45.87; only **32 frames (0.0 %) over 16.7 ms** and 4 over 33.3 ms. Game thread p50
  **2.85 ms** / p95 **3.99 ms**, render thread p50 6.21 / p95 9.17, GPU p50 5.06 / p95 8.19.
- Runtime bench evidence:
  - app scale applied at **1.30** and restored to **1.00**;
  - footsteps counted while walking a flat run at 250 cm/s;
  - ambience bed fired after the scheduled interval;
  - subtitle captured on screen;
  - crosshair opacity **1.00 → 0.00** after 3.16 s without a target.
- Evidence and screenshots: `production/evidence/audio-01-feedback-accessibility-2026-12-14.md`.
- Packaged main menu relaunched from the final artifact and shows **v0.5.0-alpha · build 20261214**.

---

## 🎮 Default Controls & Keybindings

| Action | Key / Input | Description |
|---|---|---|
| **Move Forward** | `Z` | Rebindable in Réglages → CONTRÔLES |
| **Move Back** | `S` | Rebindable |
| **Move Left** | `Q` | Rebindable |
| **Move Right** | `D` | Rebindable |
| **Look** | `Mouse` | First-person camera look |
| **Jump** | `Space` | Jump / swim up |
| **Mine / Attack** | `Left Mouse Button` | Mine the targeted voxel or strike a mob |
| **Place / Interact** | `Right Mouse Button` | Place a block, or open Crafting Table / Furnace / container |
| **Quick Slots 1–9** | `1`–`9` / `Scroll Wheel` | Select the active hotbar slot |
| **Inventory** | `E` | Open the inventory, 2×2 hand crafting and recipe book |
| **Close Panel** | `Tab` | Close the inventory / crafting / container panel |
| **Drop Item** | `A` | Drop from the active slot, or the hovered slot in a panel |
| **Block Info** | `Hover Raycast` | Targeted block name and remaining durability |

The nineteen gameplay inputs are rebindable. **Look** stays on its authored mouse input. Click a
key chip, press the new key (or click, for movement/jump/mine/place), and the binding is applied
and saved immediately. **ÉCHAP** cancels; **RÉINITIALISER LES TOUCHES** restores the defaults.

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

1. Right-click `Lamplighter.uproject` → **Generate Visual Studio project files**.
2. Open `Lamplighter.sln` and build `Development Editor | Win64`.
3. Open the project and press **Play**, or run the packaged `Lamplighter.exe`.

---

## 🗺️ Roadmap — Next

### v0.6 targets
- Generic status effects (COMBAT-04) on top of GAS: duration, amplifier, immunity, stacking.
- Loot tables with context and a real XP pipeline (LOOT-01); death vs despawn distinction.
- Save/load round-trip for active effects.
- Authored audio assets replacing the procedural placeholders, with the same cue names.
- A second POI family and ruin/decal kit.
- The manual 15-minute explore → encounter → loot → save → continue route.

### Still ahead
- Liquids and bounded cellular simulation.
- Remaining biomes, POI families and content.
- 192-block height, full light propagation and the async voxel endgame.
- Cameras, colony, multiplayer groundwork and the v0.5 milestone gate work.

Carried over from v0.4: weather polish, full biome set, ruins/POI kits, liquids, authored sound,
localization and multiplayer.

---

## ⚠️ Known Limitations

- **Look** is not rebindable yet; it needs Enhanced Input user settings.
- Arrow-key movement alternates and gamepad buttons are preserved but not exposed in the rebind UI.
- The **light/fuel arc** is deferred: torches are still infinite, so there is no handheld fuel
  value to display. It returns with the first fuel-consuming light item.
- Procedural audio is a placeholder palette; the cue names and volumes are ready for authored
  recordings.
- The UI text scale is applied as a global Slate scale. At 130 % on a 1024×768 screen some screens
  may need scrolling; the 4:3 target has been checked at 100 %.

---

## 🤖 Use of AI

AI has been used for documentation, code comments, implementation plans, and **2D UI art
generation** (Gemini: item/block icons, steel panel skins, button plaque and the New World banner).
Every generated image was processed, keyed/cropped, integrated into native UMG and validated
in-engine by hand. All gameplay, engine, audio synthesis, networking and tooling code was
implemented by hand.

---

*Keep the light. Keep watch.*
