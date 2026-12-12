#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Combat/DamageTypes.h"
#include "PlayerVitalSystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDamageTypeRulesTest,
	"Lamplighter.Combat.DamageTypeRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDamageTypeRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("melee uses armor"), LamplighterCombat::UsesArmor(EDamageType::Melee));
	TestTrue(TEXT("projectile uses armor"), LamplighterCombat::UsesArmor(EDamageType::Projectile));
	TestTrue(TEXT("explosion uses armor"), LamplighterCombat::UsesArmor(EDamageType::Explosion));
	TestFalse(TEXT("fire bypasses armor"), LamplighterCombat::UsesArmor(EDamageType::Fire));
	TestFalse(TEXT("fall bypasses armor"), LamplighterCombat::UsesArmor(EDamageType::Fall));
	TestFalse(TEXT("poison bypasses armor"), LamplighterCombat::UsesArmor(EDamageType::Poison));

	TestTrue(TEXT("fire can kill"), LamplighterCombat::CanKill(EDamageType::Fire));
	TestFalse(TEXT("poison cannot kill"), LamplighterCombat::CanKill(EDamageType::Poison));
	TestFalse(TEXT("drowning cannot kill"), LamplighterCombat::CanKill(EDamageType::Drowning));

	TestEqual(TEXT("melee tag"), LamplighterCombat::GetDamageTag(EDamageType::Melee), FName(TEXT("Damage.Melee")));
	TestEqual(TEXT("generic tag"), LamplighterCombat::GetDamageTag(EDamageType::Generic), FName(TEXT("Damage.Generic")));

	const FDamageContext Poison(10.0f, EDamageType::Poison);
	TestFalse(TEXT("poison context is non-lethal"), Poison.bCanKill);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerDamageContextTest,
	"Lamplighter.Combat.PlayerDamageContext",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerDamageContextTest::RunTest(const FString& Parameters)
{
	UPlayerVitalSystem* Vitals = NewObject<UPlayerVitalSystem>(GetTransientPackage());
	TestNotNull(TEXT("vitals created"), Vitals);
	if (!Vitals)
	{
		return false;
	}

	Vitals->MaxHealth = 20.0f;
	Vitals->CurrentHealth = 20.0f;
	Vitals->Armor = 10.0f;
	Vitals->bIsAlive = true;

	// Fire bypasses armor.
	const float FireDealt = Vitals->ApplyDamageContext(FDamageContext(4.0f, EDamageType::Fire));
	TestEqual(TEXT("fire damage is not mitigated"), FireDealt, 4.0f, 0.001f);
	TestEqual(TEXT("fire health"), Vitals->CurrentHealth, 16.0f, 0.001f);

	// Melee is mitigated by the armor formula.
	Vitals->CurrentHealth = 20.0f;
	const float MeleeDealt = Vitals->ApplyDamageContext(FDamageContext(4.0f, EDamageType::Melee));
	TestTrue(TEXT("melee damage is mitigated"), MeleeDealt < 4.0f);
	TestTrue(TEXT("melee health is above fire health"), Vitals->CurrentHealth > 16.0f);

	// Poison cannot reduce the player below 1 HP.
	Vitals->CurrentHealth = 5.0f;
	const float PoisonDealt = Vitals->ApplyDamageContext(FDamageContext(100.0f, EDamageType::Poison));
	TestEqual(TEXT("poison stops at one HP"), PoisonDealt, 4.0f, 0.001f);
	TestEqual(TEXT("poison leaves one HP"), Vitals->CurrentHealth, 1.0f, 0.001f);
	TestTrue(TEXT("player remains alive"), Vitals->bIsAlive);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
