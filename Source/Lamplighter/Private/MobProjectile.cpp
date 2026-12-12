#include "MobProjectile.h"

#include "PlayerVitalSystem.h"
#include "Combat/DamageTypes.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/ProjectileMovementComponent.h"

AMobProjectile::AMobProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionComp = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	CollisionComp->InitSphereRadius(8.0f);
	CollisionComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionComp->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	RootComponent = CollisionComp;

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
	ProjectileMovement->UpdatedComponent = CollisionComp;
	ProjectileMovement->InitialSpeed = Speed;
	ProjectileMovement->MaxSpeed = Speed;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->ProjectileGravityScale = 0.0f;

	CollisionComp->OnComponentHit.AddDynamic(this, &AMobProjectile::OnHit);
}

void AMobProjectile::BeginPlay()
{
	Super::BeginPlay();

	SetLifeSpan(5.0f);

	if (ProjectileMovement)
	{
		ProjectileMovement->InitialSpeed = Speed;
		ProjectileMovement->MaxSpeed = Speed;
	}
}

void AMobProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (OtherActor && OtherActor != GetInstigator() && OtherActor != GetOwner())
	{
		if (UPlayerVitalSystem* Vitals = OtherActor->FindComponentByClass<UPlayerVitalSystem>())
		{
			FDamageContext Context(Damage, EDamageType::Projectile, GetInstigator());
			Context.Source = this;
			Context.HitLocation = Hit.ImpactPoint;
			Context.HitNormal = Hit.ImpactNormal;
			Vitals->ApplyDamageContext(Context);

			if (Vitals->bIsAlive)
			{
				if (ACharacter* Character = Cast<ACharacter>(OtherActor))
				{
					const FVector KnockDir = ProjectileMovement
						? ProjectileMovement->Velocity.GetSafeNormal2D()
						: GetActorForwardVector();
					Character->LaunchCharacter(
						KnockDir * 200.0f + FVector(0.0f, 0.0f, 140.0f), false, false);
				}
			}
		}
	}

	Destroy();
}