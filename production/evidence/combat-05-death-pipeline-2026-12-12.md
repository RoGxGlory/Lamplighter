# COMBAT-05 — Unified death pipeline PIE validation (2026-12-12)

**Verdict:** PASS for the shared death event, player/mob coverage, damage category and
duplicate suppression.
**Environment:** UE 5.8.2, `Lvl_FirstPersonTest`, EngineWire MCP.

## Test

1. Started PIE on a fresh save and read `AGameplayPlayerController::GetDeathPipeline()`:
   count 0.
2. Called `UPlayerVitalSystem::Kill()` on the possessed pawn.
3. Read the count and the `LogLamplighterDeath` lines.
4. Spawned a Rock Elemental through `UMobSpawnerSystem::SpawnMobByType`, then applied a lethal
   `FDamageContext` with `EDamageType::Melee`.
5. Read the count and the log again.

## Observed

```text
COUNT_BEFORE 1
PIPE <... DeathPipelineSubsystem_0 ...>
COUNT_AFTER 2
MOB_ALIVE False
DMG 40.0
```

```text
[36.052] LogLamplighterDeath: Log: Death #1: victim=BP_HorrorCharacter_C_0 killer=None type=Damage.Generic player=yes
[64.327] LogLamplighterDeath: Log: Death #2: victim=MobCharacter_0 killer=None type=Damage.Melee player=no
```

The mob's 1000 raw damage was clamped by its 40 HP/armor pool (40.0 reported), and the death
event still carried `Damage.Melee`. The count read before the player kill in the same session was
0; the first line above already includes it, hence the `COUNT_BEFORE 1` in the second script.

## Rules covered by automation

`Lamplighter.Combat.DeathPipelineMob`:
- one lethal typed hit reports exactly one event;
- victim, killer and `Melee` category are preserved;
- a second hit on a dead mob does not report again;
- destroying a mob outside `HandleDeath` (despawn path) reports nothing.

`Lamplighter.Combat.DeathPipelinePlayer`:
- `Kill()` reports one event with `bWasPlayer` and `Generic`;
- respawn + second kill reports a second event (no per-actor suppression bug).

## Limitations

- The pipeline is observational; persisting kill statistics is future save work.
- DOT-only deaths without a captured instant context report `Generic`.
- Full suite after this slice: **70/70**.
