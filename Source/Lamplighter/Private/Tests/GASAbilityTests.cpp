#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AbilitySystemTestPawn.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GAS/CharacterAttributeSet.h"
#include "GAS/CharacterGameplayEffects.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MobCharacter.h"
#include "PlayerVitalSystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/GameplayPlayerController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASAttributeClampTest,
	"Lamplighter.GAS.AttributeClamp",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASAttributeClampTest::RunTest(const FString& Parameters)
{
	UCharacterAttributeSet* Set = NewObject<UCharacterAttributeSet>(GetTransientPackage());
	TestNotNull(TEXT("attribute set created"), Set);
	if (!Set)
	{
		return false;
	}

	Set->InitializeAttributes(20.0f, 100.0f, 0.0f, 1.0f, 600.0f);
	TestEqual(TEXT("max health initialized"), Set->GetMaxHealth(), 20.0f, 0.001f);
	TestEqual(TEXT("health starts full"), Set->GetHealth(), 20.0f, 0.001f);
	TestEqual(TEXT("stamina starts full"), Set->GetStamina(), 100.0f, 0.001f);
	TestEqual(TEXT("move speed initialized"), Set->GetMoveSpeed(), 600.0f, 0.001f);

	float AboveMax = 35.0f;
	Set->PreAttributeChange(UCharacterAttributeSet::GetHealthAttribute(), AboveMax);
	TestEqual(TEXT("health clamps above max"), AboveMax, 20.0f, 0.001f);

	float BelowZero = -5.0f;
	Set->PreAttributeChange(UCharacterAttributeSet::GetHealthAttribute(), BelowZero);
	TestEqual(TEXT("health clamps below zero"), BelowZero, 0.0f, 0.001f);

	float StaminaAboveMax = 150.0f;
	Set->PreAttributeChange(UCharacterAttributeSet::GetStaminaAttribute(), StaminaAboveMax);
	TestEqual(TEXT("stamina clamps above max"), StaminaAboveMax, 100.0f, 0.001f);

	float ArmorAboveMax = 50.0f;
	Set->PreAttributeChange(UCharacterAttributeSet::GetArmorAttribute(), ArmorAboveMax);
	TestEqual(TEXT("armor clamps above 20"), ArmorAboveMax, 20.0f, 0.001f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASArmorFormulaTest,
	"Lamplighter.GAS.ArmorFormula",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASArmorFormulaTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("no armor keeps raw damage"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(10.0f, 0.0f), 10.0f, 0.001f);
	TestEqual(TEXT("10 armor reduces 10 damage to 8"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(10.0f, 10.0f), 8.0f, 0.001f);
	TestEqual(TEXT("20 armor reduces 10 damage to 4"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(10.0f, 20.0f), 4.0f, 0.001f);
	TestEqual(TEXT("armor above 20 is clamped"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(10.0f, 30.0f), 4.0f, 0.001f);
	TestEqual(TEXT("high damage keeps armor floor reduction"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(100.0f, 20.0f), 84.0f, 0.001f);
	TestEqual(TEXT("zero damage stays zero"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(0.0f, 20.0f), 0.0f, 0.001f);
	TestEqual(TEXT("negative armor is clamped to zero"),
		UCharacterAttributeSet::ComputeDamageAfterArmor(10.0f, -5.0f), 10.0f, 0.001f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASDamageEffectTest,
	"Lamplighter.GAS.DamageEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASDamageEffectTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the GAS test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AAbilitySystemTestPawn* Pawn = World ? World->SpawnActor<AAbilitySystemTestPawn>() : nullptr;
	TestNotNull(TEXT("test pawn spawned"), Pawn);
	if (!Pawn)
	{
		return false;
	}

	UAbilitySystemGlobals::Get().InitGlobalData();
	UAbilitySystemComponent* AbilitySystem = Pawn->GetAbilitySystemComponent();
	TestNotNull(TEXT("test pawn has an ability system"), AbilitySystem);
	if (!AbilitySystem)
	{
		return false;
	}

	UCharacterAttributeSet* Set = NewObject<UCharacterAttributeSet>(Pawn);
	TestNotNull(TEXT("attribute set created"), Set);
	if (!Set)
	{
		return false;
	}

	AbilitySystem->AddAttributeSetSubobject(Set);
	Set->InitializeAttributes(20.0f, 100.0f, 0.0f, 1.0f, 600.0f);

	TestTrue(TEXT("damage effect applies"),
		CharacterGameplayEffects::ApplyDamage(AbilitySystem, 5.0f));
	TestEqual(TEXT("damage effect reduces health"), Set->GetHealth(), 15.0f, 0.001f);

	TestTrue(TEXT("healing effect applies"),
		CharacterGameplayEffects::ApplyHealing(AbilitySystem, 3.0f));
	TestEqual(TEXT("healing effect restores health"), Set->GetHealth(), 18.0f, 0.001f);

	Set->SetMaxHealth(10.0f);
	TestEqual(TEXT("lowering max health clamps current health"), Set->GetHealth(), 10.0f, 0.001f);
	Set->SetMaxHealth(20.0f);
	TestEqual(TEXT("raising max health does not restore health"), Set->GetHealth(), 10.0f, 0.001f);

	TestTrue(TEXT("lethal damage effect applies"),
		CharacterGameplayEffects::ApplyDamage(AbilitySystem, 100.0f));
	TestEqual(TEXT("health clamps at zero"), Set->GetHealth(), 0.0f, 0.001f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASMobDamageTest,
	"Lamplighter.GAS.MobDamageThroughEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASMobDamageTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the mob GAS test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AMobCharacter* Mob = World ? World->SpawnActor<AMobCharacter>() : nullptr;
	TestNotNull(TEXT("mob spawned"), Mob);
	if (!Mob)
	{
		return false;
	}

	UAbilitySystemGlobals::Get().InitGlobalData();
	Mob->InitializeMob(EMobType::RockElemental, nullptr);

	UCharacterAttributeSet* Set = Mob->GetCharacterAttributeSet();
	TestNotNull(TEXT("mob attribute set exists"), Set);
	if (!Set)
	{
		return false;
	}

	TestEqual(TEXT("rock elemental max health"), Set->GetMaxHealth(), 40.0f, 0.001f);
	TestEqual(TEXT("rock elemental armor initialized"), Set->GetArmor(), 4.0f, 0.001f);
	TestEqual(TEXT("mob starts at full health"), Set->GetHealth(), 40.0f, 0.001f);

	const float Dealt = Mob->ApplyMobDamage(10.0f, nullptr);
	TestEqual(TEXT("armor mitigates the hit"), Dealt, 9.68f, 0.01f);
	TestEqual(TEXT("mob health reflects the GAS effect"), Set->GetHealth(), 30.32f, 0.01f);

	AActor* DamageSource = World->SpawnActor<AActor>();
	TestNotNull(TEXT("damage source spawned"), DamageSource);
	if (DamageSource)
	{
		USceneComponent* SourceRoot = NewObject<USceneComponent>(DamageSource);
		DamageSource->SetRootComponent(SourceRoot);
		SourceRoot->RegisterComponent();
		DamageSource->SetActorLocation(Mob->GetActorLocation() + FVector(100.0f, 0.0f, 0.0f));

		Mob->ApplyMobDamage(1.0f, DamageSource);
		TestTrue(TEXT("non-lethal damage applies knockback"),
			Mob->LastKnockbackVelocity.Size2D() > 1.0f);

		// The impulse must actually reach CharacterMovement, not just be recorded.
		WorldWrapper.TickTestWorld(0.1f);
		TestTrue(TEXT("knockback physically moves the mob"),
			Mob->GetVelocity().Size2D() > 1.0f);
	}

	Mob->SetHealthValue(3.0f);
	TestEqual(TEXT("SetHealthValue writes through GAS"), Set->GetHealth(), 3.0f, 0.001f);

	Mob->ApplyMobDamage(100.0f, nullptr);
	TestEqual(TEXT("lethal damage clamps health"), Set->GetHealth(), 0.0f, 0.001f);
	TestFalse(TEXT("mob dies at zero health"), Mob->bIsAlive);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASDamageOverTimeTest,
	"Lamplighter.GAS.DamageOverTime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASDamageOverTimeTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the DOT test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AAbilitySystemTestPawn* Pawn = World ? World->SpawnActor<AAbilitySystemTestPawn>() : nullptr;
	TestNotNull(TEXT("test pawn spawned"), Pawn);
	if (!Pawn)
	{
		return false;
	}

	UAbilitySystemGlobals::Get().InitGlobalData();
	UAbilitySystemComponent* AbilitySystem = Pawn->GetAbilitySystemComponent();
	TestNotNull(TEXT("test pawn has an ability system"), AbilitySystem);
	if (!AbilitySystem)
	{
		return false;
	}

	UCharacterAttributeSet* Set = NewObject<UCharacterAttributeSet>(Pawn);
	TestNotNull(TEXT("attribute set created"), Set);
	if (!Set)
	{
		return false;
	}
	AbilitySystem->AddAttributeSetSubobject(Set);
	AbilitySystem->InitAbilityActorInfo(Pawn, Pawn);
	Set->InitializeAttributes(20.0f, 100.0f, 0.0f, 1.0f, 600.0f);

	const FActiveGameplayEffectHandle Burn = CharacterGameplayEffects::ApplyBurning(
		AbilitySystem, 1.0f, 4.0f);
	TestTrue(TEXT("burning effect applies"), Burn.IsValid());
	TestEqual(TEXT("burning does not tick on application"), Set->GetHealth(), 20.0f, 0.001f);

	const FActiveGameplayEffect* ActiveBurn = AbilitySystem->GetActiveGameplayEffect(Burn);
	TestNotNull(TEXT("burning is active"), ActiveBurn);
	if (ActiveBurn)
	{
		TestTrue(TEXT("burning has a period"), ActiveBurn->GetPeriod() > 0.0f);
		TestTrue(TEXT("burning period timer is active"),
			World->GetTimerManager().IsTimerActive(ActiveBurn->PeriodHandle));
	}

	const double TimeBefore = World->GetTimeSeconds();
	for (int32 TickIndex = 0; TickIndex < 4; ++TickIndex)
	{
		WorldWrapper.TickTestWorld(0.4f);
	}
	TestTrue(TEXT("DOT test world advances past one period"),
		World->GetTimeSeconds() - TimeBefore >= 1.0f);
	TestEqual(TEXT("burning tick deals damage"), Set->GetHealth(), 19.0f, 0.001f);
	AbilitySystem->RemoveActiveGameplayEffect(Burn);

	const FActiveGameplayEffectHandle Poison = CharacterGameplayEffects::ApplyPoisoning(
		AbilitySystem, 1.0f, 6.0f);
	TestTrue(TEXT("poison effect applies"), Poison.IsValid());
	TestEqual(TEXT("poison does not tick on application"), Set->GetHealth(), 19.0f, 0.001f);

	for (int32 TickIndex = 0; TickIndex < 4; ++TickIndex)
	{
		WorldWrapper.TickTestWorld(0.4f);
	}
	TestEqual(TEXT("poison tick deals damage"), Set->GetHealth(), 18.0f, 0.001f);

	Set->SetHealth(1.0f);
	for (int32 TickIndex = 0; TickIndex < 4; ++TickIndex)
	{
		WorldWrapper.TickTestWorld(0.4f);
	}
	TestEqual(TEXT("poison cannot kill"), Set->GetHealth(), 1.0f, 0.001f);

	AbilitySystem->RemoveActiveGameplayEffect(Poison);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGASPlayerVitalsTest,
	"Lamplighter.GAS.PlayerVitalsThroughBlueprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGASPlayerVitalsTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the player GAS test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UClass* PlayerClass = StaticLoadClass(
		APawn::StaticClass(),
		nullptr,
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter_C"));
	TestNotNull(TEXT("horror player Blueprint loads"), PlayerClass);
	if (!World || !PlayerClass)
	{
		return false;
	}

	APawn* Player = World->SpawnActor<APawn>(PlayerClass, FTransform::Identity);
	TestNotNull(TEXT("player Blueprint spawns"), Player);
	if (!Player)
	{
		return false;
	}

	UPlayerVitalSystem* Vitals = Player->FindComponentByClass<UPlayerVitalSystem>();
	TestNotNull(TEXT("player has a vital system"), Vitals);
	if (!Vitals)
	{
		return false;
	}

	TestNotNull(TEXT("vital system creates an ability system"),
		Vitals->GetAbilitySystemComponent());
	UCharacterAttributeSet* Set = Vitals->GetCharacterAttributeSet();
	TestNotNull(TEXT("vital system owns the shared attribute set"), Set);
	if (!Set)
	{
		return false;
	}

	TestEqual(TEXT("player starts at full health"), Set->GetHealth(), 20.0f, 0.001f);
	TestEqual(TEXT("player starts at full stamina"), Set->GetStamina(), 100.0f, 0.001f);

	TestEqual(TEXT("unarmored damage passes through"),
		Vitals->ApplyDamage(4.0f, nullptr), 4.0f, 0.001f);
	TestEqual(TEXT("health reflects the damage effect"), Set->GetHealth(), 16.0f, 0.001f);

	TestEqual(TEXT("healing passes through"), Vitals->Heal(3.0f), 3.0f, 0.001f);
	TestEqual(TEXT("health reflects the healing effect"), Set->GetHealth(), 19.0f, 0.001f);

	Vitals->SetArmor(10.0f);
	TestEqual(TEXT("armor is written to GAS"), Set->GetArmor(), 10.0f, 0.001f);
	TestEqual(TEXT("armor mitigates 10 damage to 8"),
		Vitals->ApplyDamage(10.0f, nullptr), 8.0f, 0.001f);
	TestEqual(TEXT("health reflects mitigated damage"), Set->GetHealth(), 11.0f, 0.001f);

	TestTrue(TEXT("stamina can be consumed"), Vitals->ConsumeStamina(25.0f));
	TestEqual(TEXT("stamina reflects the change"), Set->GetStamina(), 75.0f, 0.001f);
	TestFalse(TEXT("stamina consumption is rejected when short"),
		Vitals->ConsumeStamina(100.0f));

	// Eye Elemental beam regression: typed magic damage must not root or lock the player.
	UCharacterMovementComponent* Movement = Player->FindComponentByClass<UCharacterMovementComponent>();
	TestNotNull(TEXT("player has a character movement component"), Movement);
	if (Movement)
	{
		Movement->SetMovementMode(MOVE_Walking);
		const float WalkSpeedBefore = Movement->MaxWalkSpeed;
		Vitals->SetArmor(0.0f);
		const float HealthBeforeBeam = Set->GetHealth();
		FDamageContext EyeBeam(1.5f, EDamageType::Magic, nullptr);
		Vitals->ApplyDamageContext(EyeBeam);
		TestEqual(TEXT("eye beam damage is applied"), Set->GetHealth(),
			HealthBeforeBeam - 1.5f, 0.001f);
		TestEqual(TEXT("eye beam leaves movement mode on walking"),
			Movement->MovementMode, MOVE_Walking);
		TestEqual(TEXT("eye beam does not change walk speed"),
			Movement->MaxWalkSpeed, WalkSpeedBefore, 0.001f);
	}

	Vitals->Kill();
	TestFalse(TEXT("kill marks the player dead"), Vitals->bIsAlive);
	TestEqual(TEXT("kill clamps health at zero"), Set->GetHealth(), 0.0f, 0.001f);

	Vitals->Respawn(FVector(100.0f, 100.0f, 100.0f));
	TestTrue(TEXT("respawn restores the alive state"), Vitals->bIsAlive);
	TestEqual(TEXT("respawn restores full health"), Set->GetHealth(), 20.0f, 0.001f);
	TestEqual(TEXT("respawn restores full stamina"), Set->GetStamina(), 100.0f, 0.001f);
	TestTrue(TEXT("respawn teleports the player"),
		Player->GetActorLocation().Equals(FVector(100.0f, 100.0f, 100.0f), 1.0f));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobHitsPlayerCombatTest,
	"Lamplighter.Combat.MobHitsPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobHitsPlayerCombatTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the mob attack test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UClass* PlayerClass = StaticLoadClass(
		APawn::StaticClass(),
		nullptr,
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter_C"));
	TestNotNull(TEXT("horror player Blueprint loads"), PlayerClass);
	if (!World || !PlayerClass)
	{
		return false;
	}

	APawn* Player = World->SpawnActor<APawn>(PlayerClass, FTransform::Identity);
	AMobCharacter* Spider = World->SpawnActor<AMobCharacter>(
		AMobCharacter::StaticClass(),
		FVector(100.0f, 0.0f, 0.0f),
		FRotator::ZeroRotator);
	TestNotNull(TEXT("player pawn spawns"), Player);
	TestNotNull(TEXT("spider spawns"), Spider);
	if (!Player || !Spider)
	{
		return false;
	}

	UPlayerVitalSystem* Vitals = Player->FindComponentByClass<UPlayerVitalSystem>();
	TestNotNull(TEXT("player vital system exists"), Vitals);
	if (!Vitals)
	{
		return false;
	}

	UCharacterAttributeSet* Set = Vitals->GetCharacterAttributeSet();
	UAbilitySystemComponent* PlayerAbilitySystem = Vitals->GetAbilitySystemComponent();
	TestNotNull(TEXT("player attribute set exists"), Set);
	TestNotNull(TEXT("player ability system exists"), PlayerAbilitySystem);
	if (!Set || !PlayerAbilitySystem)
	{
		return false;
	}

	Spider->InitializeMob(EMobType::Spider, nullptr);
	const float HealthBefore = Set->GetHealth();
	const int32 EffectsBefore = PlayerAbilitySystem->GetNumActiveGameplayEffects();

	Spider->PerformAttack(Player);

	TestTrue(TEXT("spider melee damages the player"), Set->GetHealth() < HealthBefore);
	TestTrue(TEXT("spider applies poison to the player"),
		PlayerAbilitySystem->GetNumActiveGameplayEffects() > EffectsBefore);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerMeleeCombatTest,
	"Lamplighter.Combat.PlayerMeleeHitsMob",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerMeleeCombatTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the melee combat test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	UClass* PlayerClass = StaticLoadClass(
		APawn::StaticClass(),
		nullptr,
		TEXT("/Game/Variant_Horror/Blueprints/BP_HorrorCharacter.BP_HorrorCharacter_C"));
	TestNotNull(TEXT("horror player Blueprint loads"), PlayerClass);
	if (!World || !PlayerClass)
	{
		return false;
	}

	APawn* Player = World->SpawnActor<APawn>(PlayerClass, FTransform::Identity);
	AMobCharacter* Mob = World->SpawnActor<AMobCharacter>(
		AMobCharacter::StaticClass(),
		FVector(200.0f, 0.0f, 0.0f),
		FRotator::ZeroRotator);
	AGameplayPlayerController* PlayerController = World->SpawnActor<AGameplayPlayerController>();
	TestNotNull(TEXT("player pawn spawns"), Player);
	TestNotNull(TEXT("mob spawns"), Mob);
	TestNotNull(TEXT("player controller spawns"), PlayerController);
	if (!Player || !Mob || !PlayerController)
	{
		return false;
	}

	PlayerController->Possess(Player);
	PlayerController->SetControlRotation(FRotator::ZeroRotator);

	Mob->InitializeMob(EMobType::RockElemental, nullptr);
	UCharacterAttributeSet* Set = Mob->GetCharacterAttributeSet();
	TestNotNull(TEXT("mob attribute set exists"), Set);
	if (!Set)
	{
		return false;
	}

	const float HealthBefore = Set->GetHealth();
	TestTrue(TEXT("player melee attack hits the mob"), PlayerController->TryMeleeAttack());
	TestTrue(TEXT("mob loses health from the player attack"), Set->GetHealth() < HealthBefore);
	TestTrue(TEXT("player attack knocks the mob back"),
		Mob->LastKnockbackVelocity.Size2D() > 1.0f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMobGroundingTest,
	"Lamplighter.Combat.MobGrounding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMobGroundingTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper WorldWrapper;
	if (!WorldWrapper.CreateTestWorld(EWorldType::Game))
	{
		AddError(TEXT("could not create the mob grounding test world"));
		return false;
	}
	WorldWrapper.BeginPlayInTestWorld();

	UWorld* World = WorldWrapper.GetTestWorld();
	AMobCharacter* Mob = World ? World->SpawnActor<AMobCharacter>() : nullptr;
	TestNotNull(TEXT("mob spawned"), Mob);
	if (!Mob)
	{
		return false;
	}

	USkeletalMeshComponent* Mesh = Mob->GetMesh();
	UCapsuleComponent* Capsule = Mob->GetCapsuleComponent();
	TestNotNull(TEXT("mob mesh exists"), Mesh);
	TestNotNull(TEXT("mob capsule exists"), Capsule);
	if (!Mesh || !Capsule)
	{
		return false;
	}

	Mob->InitializeMob(EMobType::RockElemental, nullptr);
	const float RockHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	TestEqual(TEXT("base mob capsule half height for the rock type"), RockHalfHeight, 90.0f, 0.1f);
	TestEqual(TEXT("rock type mesh feet align with the capsule bottom"),
		static_cast<float>(Mesh->GetRelativeLocation().Z), -RockHalfHeight, 0.1f);

	Mob->InitializeMob(EMobType::Spider, nullptr);
	const float SpiderHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	TestTrue(TEXT("spider capsule is shorter than the rock type"),
		SpiderHalfHeight < RockHalfHeight);
	TestEqual(TEXT("spider mesh feet follow the smaller capsule"),
		static_cast<float>(Mesh->GetRelativeLocation().Z), -SpiderHalfHeight, 0.1f);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
