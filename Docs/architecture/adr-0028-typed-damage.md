# ADR-0028: Typed damage context and per-category mitigation

## Status
Accepted

## Date
2026-12-12

## References
- `Source/Lamplighter/Public/Combat/DamageTypes.h`
- `Source/Lamplighter/Private/Combat/DamageTypes.cpp`
- `Source/Lamplighter/Public/PlayerVitalSystem.h`
- `Source/Lamplighter/Public/MobCharacter.h`
- `Source/Lamplighter/Private/MobProjectile.cpp`
- `Source/Lamplighter/Private/EyeElementalCharacter.cpp`
- ADR-0023 (GAS stats/damage)
- `Docs/architecture/minecraft-gap-register.md` §11

## Context

Combat v1 had one `float` damage path. `ApplyDamage` and `ApplyMobDamage` always applied the
Minecraft armor formula, and poison lethality was special-cased inside the periodic effect. This
made it impossible to express that fire and fall bypass armor, that poison cannot kill, or that a
projectile/explosion/contact event should be distinguishable for cues, loot context and future
status effects. The gap register flagged typed `DamageSource`/tags as the next combat item.

## Decision

1. **One shared `EDamageType`** (`Generic`, `Melee`, `Projectile`, `Explosion`, `Fire`, `Fall`,
   `Poison`, `Contact`, `Magic`, `Drowning`).
2. **One plain `FDamageContext`** carrying amount, type, instigator, source, hit location/normal,
   an armor override, a can-kill flag, and an optional cue tag. It owns no actor and is safe to
   pass through Blueprint, tests, logs and future snapshots.
3. **Rules are keyed on the type, not strings:**
   - armor applies to `Generic`, `Melee`, `Projectile`, `Explosion`, `Contact`, `Magic`;
   - armor is bypassed by `Fire`, `Fall`, `Poison`, `Drowning`;
   - `Poison` and `Drowning` cannot reduce health below 1; every other type can kill.
4. **The legacy APIs remain source-compatible.** `ApplyDamage(Amount, Source)` and
   `ApplyMobDamage(Amount, Source, bIgnoreArmor)` build a `Generic` context and forward to the
   typed entry points. Existing Blueprints and tests keep working.
5. **Both actors use the same evaluator.** `UPlayerVitalSystem::ApplyDamageContext` and
   `AMobCharacter::ApplyMobDamageContext` apply armor, non-lethal flooring, GAS effect execution,
   retaliation/knockback (mob), and death. No call site re-implements the formula.
6. **Call sites are typed:** player melee → `Melee`; mob projectile → `Projectile`; creeper →
   `Explosion`; eye beam → `Magic`; mob melee/contact → `Melee`/`Contact`; sunlight burning →
   `Fire`; spider poison DOT remains the existing periodic `Poison` effect.
7. **Convergence Angels are separate from nest Angels.** They are tagged
   `NestId = Convergence`, are non-persistent, spawn on the day→night transition at 36–80
   blocks on a dark valid floor, and their nightly strength is
   `clamp(1 + DayCount/3, 1, 6)`. This is the `AI-02` v1 pressure loop, not a new damage rule.

## Alternatives Considered

- **String damage tags only.** Rejected: typo-prone and slow in the damage path; tags remain for
  cues/loot, not for rules.
- **A UObject `UDamageType` per category.** Rejected: heavier than needed for the rule table and
  harder to pass through a future worker snapshot; UE's `UDamageType` remains an engine-level
  concept, not this game's authority.
- **Change all call sites to pass a context and remove the old signatures.** Rejected: breaks
  existing Blueprint graphs and tests for no gameplay gain.
- **Make every type use armor and special-case poison in the effect.** Rejected: that is the
  status quo that made fire/fall wrong and kept rules scattered.

## Consequences

### Positive

- Armor, lethality and damage identity are tested in one place.
- Cues, loot context and future status effects can switch on the type without re-parsing strings.
- Legacy Blueprints keep compiling; typed call sites are explicit.
- Poison has a single non-lethal rule for both instant and periodic paths.

### Negative / limits

- The armor table is a design choice, not a full Minecraft `DamageSource` port; explosion
  resistance, enchantments, shields and difficulty scaling remain future work.
- `FDamageContext` adds fields to every damage call; the default constructor keeps simple calls
  short.
- Active effects and damage history are not yet persisted.

## Validation

- `Lamplighter.Combat.DamageTypeRules`: armor table, poison/drowning lethality, tags.
- `Lamplighter.Combat.PlayerDamageContext`: fire bypasses armor, melee is mitigated, poison
  floors at 1 HP.
- Existing `Lamplighter.GAS.*` and combat tests still pass.
- Full suite: **68/68 Success** on 2026-12-12.
