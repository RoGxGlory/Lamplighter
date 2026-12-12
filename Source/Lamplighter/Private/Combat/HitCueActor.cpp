#include "Combat/HitCueActor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AHitCueActor::AHitCueActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetAttenuationRadius(220.0f);
	Light->SetIntensity(6000.0f);
	Light->SetLightColor(FLinearColor(0.85f, 0.32f, 0.16f));

	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Core->SetupAttachment(Root);
	Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core->SetCastShadow(false);
	Core->SetReceivesDecals(false);
	Core->SetRelativeScale3D(FVector(0.18f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(
		TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Core->SetStaticMesh(SphereMesh.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(
		TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (ShapeMaterial.Succeeded())
	{
		Core->SetMaterial(0, ShapeMaterial.Object);
	}
}

void AHitCueActor::InitializeCue(const FCombatCueSpec& Spec)
{
	if (Light)
	{
		Light->SetLightColor(Spec.Color);
		Light->SetIntensity(Spec.LightIntensity);
		Light->SetAttenuationRadius(Spec.LightRadius);
	}

	if (Core)
	{
		Core->SetRelativeScale3D(FVector(0.18f * FMath::Max(0.1f, Spec.ImpactScale)));
		if (UMaterialInterface* BaseMaterial = Core->GetMaterial(0))
		{
			CoreMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
			if (CoreMaterial)
			{
				// BasicShapeMaterial exposes "Color"; if a replacement material lacks it the
				// light still carries the category colour.
				CoreMaterial->SetVectorParameterValue(TEXT("Color"), Spec.Color);
				Core->SetMaterial(0, CoreMaterial);
			}
		}
	}

	SetLifeSpan(0.2f);
}
