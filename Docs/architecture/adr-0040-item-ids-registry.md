# ADR-0040 — Stable item IDs, JSON item registry and save v3

- **Status:** Accepted (2026-12-12)
- **Deciders:** user, technical director
- **Related:** ITEM-01a, CRAFT-01, ITEM-02, SAVE-01
- **Evidence:** `production/evidence/item-01a-registry-2026-12-12.md`

## Context

Quick slots, loot and the save stored a `uint8 BlockID`. Non-block items (ingots, charcoal,
sticks, nuggets) cannot be represented: there is no id, no name/icon source, and the save schema
has no field for them. Crafting/containers/UI depth all depend on a stable item identity.

## Decision

1. **Id namespace**: 1..255 mirror block ids exactly (old saves and placement keep working);
   non-block items start at 1000. Ids are stable and never renumbered.
2. **Registry**: `FItemRegistry` loads `Config/Items.json` once; block rows are synthesized from
   `EBlockType`, JSON adds non-block rows and may override display/icon fields. Duplicate ids/keys
   are rejected. Definitions carry id, key, display name, max stack, block id, provisional
   icon-block id and a future icon path.
3. **Quick slots**: `FQuickSlotData.ItemID` is authoritative for identity/stack merge; the legacy
   `BlockID` is a normalized mirror for the Blueprint HUD and placement. Both are persisted for
   the transition (v3 writes ItemID).
4. **Save v3**: per-slot `int32 ItemID`; v1/v2 remain readable with `ItemID = BlockID`.
5. **UI**: the native inventory resolves icon/name from the registry; provisional icons reuse a
   block texture until authored item art exists.
6. **Debug/validation**: `mdw.Items.Give`, bench give/clear/open-inventory hooks and the
   `ToggleInventory` exec exist for screenshots and regression runs.

## Alternatives

- **FName ids only** (e.g. `iron_ingot`): robust but a much larger migration for save, Blueprint
  and every existing block call site; numeric ids preserve compatibility. Keys still exist in the
  registry for authored data.
- **Extend the block table with pseudo-blocks**: rejected; ingots are not placeable and would
  pollute chunk generation/collision.
- **Parallel item inventory**: rejected; two inventories fragment UI, crafting and save logic.
- **Skip the BlockID mirror**: rejected for now; the legacy Blueprint HUD and placement read it.
  ITEM-02/UI restyle removes the mirror when the HUD is replaced.

## Consequences

- Positive: items can be stored, displayed, saved and given; new content is a JSON row; old saves
  load; recipes/containers can target `ItemID`.
- Negative: the quick-slot struct has a transitional mirror; non-block items are invisible in the
  legacy HUD and cannot be dropped until the item pickup exists.
- Risks: a non-placeable item has `BlockID = 0`; every placement path must check it (guarded).
  Save v3 is unreadable by older builds (expected versioned migration).

## Validation

- Registry/key/block tests, quick-slot item-id test, save v3 non-block round-trip; 95/95.
- Inventory screenshot with Iron Ingot selected (`Saved/Screenshots/item-01-inventory.png`).
- Follow-ups: ITEM-01b recipe outputs, ITEM-02 item pickup/containers/view model, legacy HUD.
