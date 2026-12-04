#include "EnginePCH.h"
#include "GameFramework/Actor/ZombieProjectileBase.h"
#include "Asset/AssetManager.h"
#include "Collision/HitResult.h"
#include "Components/ProjectileMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Render/Material.h"
#include "Render/MaterialInstance.h"
#include "Render/Mesh.h"
#include <cmath>

AZombieProjectileBase::AZombieProjectileBase()
{
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;

	if (GetRootComponent())
	{
		GetRootComponent()->SetCollisionRadiusOverride(0.25f);
		GetRootComponent()->SetCollisionObjectTypeOverride(ECollisionChannel::Weapon);
	}

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>("ProjectileMesh");
	MeshComponent->SetupAttachment(GetRootComponent());
	MeshComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::NoCollision;
	if (UStaticMesh* SphereMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Sphere"))
	{
		MeshComponent->SetStaticMesh(SphereMesh);
	}

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>("ProjectileMovement");
	ProjectileMovement->SetUpdatedComponent(GetRootComponent());
	ProjectileMovement->InintialSpeed = 20.0f;
	ProjectileMovement->MaxSpeed = 60.0f;
	ProjectileMovement->ProjectileGravityScale = 1.0f;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bInitialVelocityInLocalSpace = false;
	ProjectileMovement->bSweepCollision = true;
	ProjectileMovement->bSimulationEnabled = false;
}

void AZombieProjectileBase::ConfigureProjectileVisual(
	const FVector& Scale,
	const FVector4& BaseColor,
	const FVector& EmissiveColor,
	float EmissiveFactor)
{
	if (!MeshComponent)
	{
		return;
	}

	MeshComponent->SetRelativeScale3D(Scale);
	if (UMaterial* BaseMaterial = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial"))
	{
		UMaterial* Mat = NewObject<UMaterial>();
		if (Mat)
		{
			Mat->CopySettingsFrom(*BaseMaterial);
			Mat->BaseColor = BaseColor;
			Mat->EmissiveColor = EmissiveColor;
			Mat->EmissiveFactor = EmissiveFactor;
			MeshComponent->SetMaterial(0, Mat);
		}
	}
}

void AZombieProjectileBase::BeginPlay()
{
	Super::BeginPlay();
	if (ProjectileMovement)
	{
		ProjectileMovement->OnProjectileImpact.AddDynamic(this, &AZombieProjectileBase::HandleMovementImpact);
		if (ProjectileMovement->bSimulationEnabled)
		{
			ProjectileMovement->Activate(true);
		}
	}
}

void AZombieProjectileBase::LaunchProjectile(
	const FVector& StartLocation,
	const FVector& Direction,
	float Speed,
	float GravityScale,
	AActor* InInstigator)
{
	UWorld* World = GetWorld();
	if (!World || World->IsNetClient() || !ProjectileMovement)
	{
		return;
	}

	const FVector SafeDir = Direction.GetSafeNormal();
	if (SafeDir.SizeSquared() <= SMALL_NUMBER || !std::isfinite(Speed) || Speed <= 0.0f)
	{
		return;
	}

	InstigatorActor = InInstigator;
	bHasImpacted = false;
	bResumeAfterInstigatorGraze = false;
	CachedFlightVelocity = SafeDir * Speed;
	if (GetRootComponent())
	{
		GetRootComponent()->SetWorldLocation(StartLocation, false);
	}

	ProjectileMovement->SetUpdatedComponent(GetRootComponent());
	ProjectileMovement->InintialSpeed = Speed;
	ProjectileMovement->MaxSpeed = FMath::Max(Speed * 2.0f, 40.0f);
	ProjectileMovement->ProjectileGravityScale = GravityScale;
	ProjectileMovement->Velocity = CachedFlightVelocity;
	ProjectileMovement->bSimulationEnabled = true;
	ProjectileMovement->Activate(true);
}

void AZombieProjectileBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->IsNetClient())
	{
		return;
	}

	if (bResumeAfterInstigatorGraze && !bHasImpacted && ProjectileMovement)
	{
		bResumeAfterInstigatorGraze = false;
		if (GetRootComponent() && CachedFlightVelocity.SizeSquared() > SMALL_NUMBER)
		{
			const FVector Nudge = CachedFlightVelocity.GetSafeNormal() * 0.35f;
			GetRootComponent()->SetWorldLocation(GetActorLocation() + Nudge, false);
		}
		ProjectileMovement->Velocity = CachedFlightVelocity;
		ProjectileMovement->bSimulationEnabled = true;
		ProjectileMovement->Activate(true);
	}
	else if (ProjectileMovement && ProjectileMovement->bSimulationEnabled && ProjectileMovement->Velocity.SizeSquared() > SMALL_NUMBER)
	{
		CachedFlightVelocity = ProjectileMovement->Velocity;
	}

	RemainingLifeTime -= DeltaTime;
	if (RemainingLifeTime <= 0.0f || bHasImpacted)
	{
		World->DestroyActor(this);
	}
}

void AZombieProjectileBase::HandleMovementImpact(AActor* OtherActor, const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World || World->IsNetClient() || bHasImpacted)
	{
		return;
	}

	if (OtherActor && OtherActor == InstigatorActor)
	{
		bResumeAfterInstigatorGraze = true;
		return;
	}

	bHasImpacted = true;
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = FVector::ZeroVector;
		ProjectileMovement->bSimulationEnabled = false;
		ProjectileMovement->Deactivate();
	}

	OnProjectileHit(OtherActor, Hit);
	World->DestroyActor(this);
}
