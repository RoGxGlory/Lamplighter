# ADR-0029: One observable death pipeline for the player and mobs

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/Combat/DeathPipelineSubsystem.h`
- `Source/Lamplighter/Private/Combat/DeathPipelineSubsystem.cpp`
- `Source/Lamplighter/Public/PlayerVitalSystem.h`
- `Source/Lamplighter/Private/PlayerVitalSystem.cpp`
- `Source/Lamplighter/Public/MobCharacter.h`
- `Source/Lamplighter/Private/MobCharacter.cpp`
- `Source/Lamplighter/Private/Tests/DeathPipelineTests.cpp`
- `production/evidence/combat-05-death-pipeline-2026-12-12.md`
- ADR-0023 (GAS stats/damage), ADR-0028 (typed damage)
- `Docs/architecture/minecraft-gap-register.md` §11

## Context

Player death and mob death evolved as two unrelated paths. `UPlayerVitalSystem::HandleDeath`
broadcasts `OnPlayerDied` and starts the respawn timer; `AMobCharacter::HandleDeath` spawns
loot/XP, broadcasts `OnMobDied`, and destroys the actor. Natural despawn is a third path that
destroys a mob without loot or XP.

That split makes a shared kill feed, death analytics, quests, boss objectives and future
multiplayer observers impossible without subscribing to every actor type. It also makes it easy
to add rewards to the wrong path. The gap register asks for one death pipeline where loot and XP
are tied to death, never to despawn.

## Decision

1. **A world-scoped `UDeathPipelineSubsystem` is the single observation point.** It exposes a
   Blueprint-assignable dynamic delegate and a native multicast delegate, both carrying
   `FDeathEvent`.
2. **`FDeathEvent` is plain data:** victim, killer, damage category, player flag, location and
   world time. It owns no actors beyond the two observed references and can be logged or tested
   without gameplay state.
3. **Each actor reports exactly once, after its own state transition.** The player reports from
   `UPlayerVitalSystem::HandleDeath`; the mob reports from `AMobCharacter::HandleDeath` before
   `OnMobDied`. Both functions guard on `bIsAlive`, so a second lethal hit cannot duplicate the
   event.
4. **The lethal damage context is preserved.** While a GAS damage effect resolves, the player and
   mob store a pending `FDamageContext`/damage type; the health-change callback uses it when it
   triggers death. `Kill()` reports `Generic`.
5. **The subsystem is observational only.** It does not set health, destroy actors, spawn loot,
   grant XP or drive UI. Actor-specific teardown stays in the actor.
6. **Despawn is not death.** `DespawnNaturally` never calls `HandleDeath`, so it cannot report a
   death or produce loot/XP. The only reward path remains `AMobCharacter::HandleDeath`.
7. **The player death screen is a subscriber, not the pipeline owner.** `UCombatFeedbackWidget`
   continues to bind to `UPlayerVitalSystem::OnPlayerDied`; future kill counters/quests can bind
   to the subsystem without depending on the UI.

## Alternatives Considered

- **Keep `OnPlayerDied` and `OnMobDied` as the only observation points.** Rejected: every new
  observer (kill feed, analytics, boss objectives, multiplayer) would need both bindings and
  actor-type knowledge.
- **Move all death execution into the subsystem.** Rejected: player respawn, mob drops, record
  removal, and actor destruction are actor-specific and would turn the subsystem into a god
  object. Observability is the shared concern.
- **Use a `UGameInstanceSubsystem`.** Rejected: deaths are world-scoped; a game-instance
  subsystem would leak state across travel/PIE worlds and complicate cleanup.
- **Use the message bus / gameplay events plugin.** Rejected for now: the native + dynamic
  delegates cover C++, Blueprint and tests with no new dependency. A message-bus bridge can be
  added later if cross-system fan-out grows.

## Consequences

### Positive

- One subscription gives every death with victim, killer and damage category.
- Loot/XP are structurally tied to death; despawn cannot accidentally reward.
- The player and mobs obey the same observable contract.
- Tests can assert the contract without knowing either actor's internals.

### Negative / limits

- The subsystem keeps a monotonic death count per world; it is diagnostics, not a persisted
  statistic. Persisting kill statistics is future save work.
- Deaths caused by periodic GAS effects without an instant context report `Generic` unless a
  pending context was captured, because the DOT tick does not carry the original hit.
- The player's death screen still consumes `OnPlayerDied` directly; that is intentional so the
  UI remains usable even if a world has no death subsystem (e.g. a minimal test map).

## Performance Implications

One delegate broadcast and one small struct copy per death. Deaths are rare; no per-frame cost.
The subsystem allocates only its own object and an integer counter per world.

## Migration Plan

- The subsystem is additive: existing `OnPlayerDied`/`OnMobDied` listeners keep working.
- New observers should bind to `UDeathPipelineSubsystem::OnDeathEvent` (Blueprint) or
  `OnDeathEventNative` (C++).
- No save schema change. `GetDeathCount()` is runtime-only.

## Validation Criteria

- `Lamplighter.Combat.DeathPipelineMob`: lethal typed damage reports one event with victim,
  killer and `Melee`; a second hit does not duplicate; destroying a mob without damage reports
  nothing.
- `Lamplighter.Combat.DeathPipelinePlayer`: `Kill()` reports one player event with `Generic`; a
  respawn followed by another kill reports a second event.
- PIE: death count moves 0 → 1 on player death and 1 → 2 on a spawned mob's death, with logs
  `Death #1 ... player=yes` and `Death #2 ... type=Damage.Melee player=no`.
- Full suite green at **70/70** (2026-12-12).

## Related Decisions

- ADR-0023 establishes GAS as the stat/damage authority.
- ADR-0028 establishes `FDamageContext` and the typed damage categories used in `FDeathEvent`.
- COMBAT-05 is the backlog item; COMBAT-06 (cues) consumes the same event next.
