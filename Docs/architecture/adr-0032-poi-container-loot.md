# ADR-0032: POI container loot v1 uses authored layout contents and persisted looted ids

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/World/POITypes.h`
- `Source/Lamplighter/Public/World/POILayout.h`
- `Source/Lamplighter/Private/World/POILayout.cpp`
- `Source/Lamplighter/Public/World/POIWorldSubsystem.h`
- `Source/Lamplighter/Private/World/POIWorldSubsystem.cpp`
- `Source/Lamplighter/Private/WorldGenerator.cpp`
- `Source/Lamplighter/Private/World/WorldSaveSystem.cpp`
- `production/evidence/loot-01-container-2026-12-12.md`
- ADR-0027 (region POIs/chapel), ADR-0026 (save v2)

## Context

POI-02 authored four chapel barrels with default contents (`Reliquary`, `CandleCache`,
`VestryDesk`, `Journal_Chapel_01`) and saved a `LootedContainers` list on each `FPOIInstance`,
but nothing could loot them. ITEM-01 (item registry, stacks, containers) is not implemented, so
a full container UI cannot be built yet. The M1 loop still needs a playable reason to enter the
chapel crypt and a persistent consequence for taking the loot.

## Decision

1. **Loot is authored in the pure layout.** `FPOIContainerSpec` carries the container id, world
   voxel and default `FPOIItemStack` contents. No per-container runtime inventory is created.
2. **The POI record stores only the looted ids.** `FPOIInstance::LootedContainers` is the
   one-time state; it already round-trips through `World.dat` v2. The contents are regenerated
   from the deterministic layout when needed.
3. **Interaction is block-native.** `AWorldGenerator::InteractWithTargetBlock` handles Barrel
   (20), resolves the POI and container voxel, and calls
   `UPOIWorldSubsystem::TryLootContainerAtVoxel`.
4. **Loot goes to the existing quick slots.** Authored stacks are added with
   `UQuickSlotsInventorySystem::TryAddItemToPlayerInventory`; overflow spawns
   `ABlockItemPickup` at the container. Evidence containers without block contents grant 10 XP.
5. **One-time and observable.** A successful loot appends the container id and broadcasts
   `OnPOIContainerLooted(ContainerId, ItemCount)`; a repeat interaction returns false and grants
   nothing.
6. **No container UI in v1.** A toast/inventory panel can subscribe to the delegate later; the
   loot model does not depend on ITEM-01.

## Alternatives Considered

- **Wait for ITEM-01/ITEM-02 and build a real container UI first.** Rejected: it blocks the
  chapel loop and the crypt loot on a registry-sized task.
- **Spawn a container actor with its own inventory.** Rejected: duplicates the authored layout,
  placement, and the existing save/POI state.
- **Persist full container contents.** Rejected: the contents are deterministic from the seed;
  only the one-time looted ids need persistence. This keeps save v2 unchanged.
- **Drop all loot on the floor instead of quick slots.** Rejected: the quick slots are the
  existing inventory authority and the HUD already reflects them.
- **Use the item registry model now.** Not available; the block-id stacks are the current item
  representation everywhere else.

## Consequences

### Positive

- The chapel is lootable now, with a persisted one-time state and no new save schema.
- Loot contents stay data-authored and deterministic; only the ids are mutable.
- Overflow is handled and evidence containers still reward the player.
- A future container UI can consume the same delegate and POI state.

### Negative / limits

- No container panel, item icons beyond block textures, or "take one stack" choice.
- Evidence containers grant XP rather than a readable note until an item/text system exists.
- Loot is block-id based; ingots/charcoal/tools wait for ITEM-01.
- The container block remains visible after looting (no "opened" visual); the delegate is the
  hook for a future visual/UI state.

## Performance Implications

One layout rebuild and a 32×32×32-max container lookup per interaction, only on a right-click.
No per-frame cost and no new persistent actors.

## Migration Plan

- ITEM-01/ITEM-02 replace `FPOIItemStack` with item ids/stacks and add a container UI; the POI
  record and `LootedContainers` remain the authority.
- The journal can grant a readable note once a note/item type exists.
- An "opened" visual can be driven from `OnPOIContainerLooted` or a replicated container state.

## Validation Criteria

- `Lamplighter.POI.ContainerLookup`: authored containers resolve by voxel, contents match
  (Reliquary diamond ore/block, journal empty), unknown voxels return null.
- PIE: Reliquary interaction returns true, quick slots receive Diamond Ore 1 and Diamond Block 2,
  a second interaction returns false, and the log records the container id.
- `WorldSaveTests` round-trips a `Reliquary` id in `LootedContainers`.
- Full suite green at **76/76** (2026-12-12).

## Related Decisions

- ADR-0027 owns the deterministic chapel layout and POI records.
- ADR-0026 owns the save v2 schema that carries `LootedContainers`.
- ITEM-01/ITEM-02 will replace the block-id loot representation.
