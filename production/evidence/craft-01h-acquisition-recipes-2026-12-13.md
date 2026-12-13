# CRAFT-01h — Furnace and power-block acquisition recipes (2026-12-13)

Build: `LamplighterEditor` Win64 Development. UE 5.8.2.
Automation: **102/102** (`RegistryMatch` covers the new recipes).
Evidence: `recipe-furnace-before.png`, `recipe-furnace-filled.png`, `recipe-furnace-crafted.png`.

## Recipes added (`Config/Recipes.json`)

| Id | Station | Shape / ingredients | Output |
| --- | --- | --- | --- |
| furnace | table | 8 cobblestone ring | Furnace ×1 |
| generator | table | 8 iron ingots around a furnace | Generator ×1 |
| electric_lamp | table | 4 iron ingots around 1 glass | Electric Lamp ×1 |
| battery | table | 4 iron ingots corners + 1 coal | Battery ×1 |
| cable | table | shapeless 1 iron ingot | Cable ×6 |

These close the acquisition loops: a player can now craft the first furnace from cobblestone and
then the power blocks from iron/glass/coal instead of relying on the playtest kit. Cable is the
cheap early power item (1 iron → 6 blocks).

## Verification (real mouse input)

Standalone `-VoxelBenchRecipeBook` run: 8 planks + 8 cobblestone, ÉTABLI open, Win32 input:

1. `recipe-furnace-before.png`: book rows Crafting Table (bright), Furnace (bright, 8×
   Cobblestone), Stick (bright), then Battery/Cable/Electric Lamp dim;
2. click the Furnace row → `recipe-furnace-filled.png`: 8 cobblestone in the ring, center empty,
   **Furnace ×1** preview, FABRIQUER enabled, status `RECETTE PLACÉE : Furnace`;
3. click FABRIQUER → `recipe-furnace-crafted.png`: grid empty, inventory planks ×8 + Furnace ×1,
   status `FABRIQUÉ : Furnace ×1`.

The book correctly flips the Furnace row to non-craftable (no cobblestone) after the craft and
keeps the remaining craftable rows on top.

## Tests

- `Lamplighter.Crafting.RegistryMatch`: 8 cobblestone → furnace, iron ring around a furnace →
  generator, 1 iron → 6 cables. All other recipe tests still pass.
- Full suite **102/102**.

## Notes / limits

- Power-block icons are still provisional (dirt/stone proxies); authored art is pending.
- The generator/lamp/battery costs are provisional balance values in JSON; tune them there.
- No crafting recipe for the barrel/chest yet (containers remain POI content).
