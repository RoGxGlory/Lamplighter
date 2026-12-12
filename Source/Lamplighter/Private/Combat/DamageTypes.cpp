#include "Combat/DamageTypes.h"

FDamageContext::FDamageContext(const float InAmount, const EDamageType InType, AActor* InInstigator)
	: Amount(InAmount)
	, Type(InType)
	, Instigator(InInstigator)
	, bCanKill(LamplighterCombat::CanKill(InType))
{
}

bool LamplighterCombat::UsesArmor(const EDamageType Type)
{
	switch (Type)
	{
	case EDamageType::Melee:
	case EDamageType::Projectile:
	case EDamageType::Explosion:
	case EDamageType::Contact:
	case EDamageType::Magic:
	case EDamageType::Generic:
		return true;
	case EDamageType::Fire:
	case EDamageType::Fall:
	case EDamageType::Poison:
	case EDamageType::Drowning:
		return false;
	default:
		return true;
	}
}

bool LamplighterCombat::CanKill(const EDamageType Type)
{
	switch (Type)
	{
	case EDamageType::Poison:
	case EDamageType::Drowning:
		return false;
	default:
		return true;
	}
}

FName LamplighterCombat::GetDamageTag(const EDamageType Type)
{
	switch (Type)
	{
	case EDamageType::Melee:      return TEXT("Damage.Melee");
	case EDamageType::Projectile: return TEXT("Damage.Projectile");
	case EDamageType::Explosion:  return TEXT("Damage.Explosion");
	case EDamageType::Fire:       return TEXT("Damage.Fire");
	case EDamageType::Fall:       return TEXT("Damage.Fall");
	case EDamageType::Poison:     return TEXT("Damage.Poison");
	case EDamageType::Contact:    return TEXT("Damage.Contact");
	case EDamageType::Magic:      return TEXT("Damage.Magic");
	case EDamageType::Drowning:   return TEXT("Damage.Drowning");
	default:                      return TEXT("Damage.Generic");
	}
}
