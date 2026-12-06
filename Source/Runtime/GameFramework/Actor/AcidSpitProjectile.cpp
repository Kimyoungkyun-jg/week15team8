#include "EnginePCH.h"
#include "GameFramework/Actor/AcidSpitProjectile.h"
#include "Game/GameTuningLua.h"
#include "Asset/AssetManager.h"
#include "Components/ParticleSystemComponent.h"
#include "Collision/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor/AcidPoolActor.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Character.h"
#include "Particles/ParticleSystem.h"
#include <cmath>

AAcidSpitProjectile::AAcidSpitProjectile()
{
	// 속도 방향(X)으로 늘인 침 덩어리. bRotationFollowsVelocity로 진행 방향을 바라본다
	ConfigureProjectileVisual(
		FVector(0.17f, 0.10f, 0.10f),
		FVector4(0.30f, 0.85f, 0.08f, 1.0f),
		FVector(0.30f, 1.0f, 0.05f),
		1.8f);

	TrailComponent = CreateDefaultSubobject<UParticleSystemComponent>("SpitTrail");
	TrailComponent->SetupAttachment(GetRootComponent());
	TrailComponent->SetAutoActivate(false);
	if (UParticleSystem* TrailTemplate = UAssetManager::LoadParticleSystem("Particles/SpitterSpitTrail.particle"))
	{
		TrailComponent->InitializeSystem(TrailTemplate);
	}
}

void AAcidSpitProjectile::BeginPlay()
{
	PoolRadius = GameTuningLua::GetSpecialZombieValue("Spitter", "PoolRadius", PoolRadius);
	PoolDuration = GameTuningLua::GetSpecialZombieValue("Spitter", "PoolDuration", PoolDuration);
	DirectImpactDamage = static_cast<int32>(std::lround(GameTuningLua::GetSpecialZombieValue(
		"Spitter", "DirectImpactDamage", static_cast<float>(DirectImpactDamage))));
	Super::BeginPlay();
	ActivateTrail();
}

void AAcidSpitProjectile::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	ActivateTrail();
}

void AAcidSpitProjectile::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	// 클라이언트는 액터 Tick이 돌지 않으므로 꼬리 파티클을 직접 진행시킨다 (AAcidPoolActor와 같은 방식)
	if (TrailComponent)
	{
		if (!TrailComponent->IsActive())
		{
			ActivateTrail();
		}
		TrailComponent->TickComponent(DeltaTime);
	}
}

void AAcidSpitProjectile::ActivateTrail()
{
	if (!TrailComponent)
	{
		return;
	}
	if (!TrailComponent->GetTemplate())
	{
		if (UParticleSystem* TrailTemplate = UAssetManager::LoadParticleSystem("Particles/SpitterSpitTrail.particle"))
		{
			TrailComponent->InitializeSystem(TrailTemplate);
		}
	}
	TrailComponent->SetVisibility(true);
	TrailComponent->SetHiddenInGame(false);
	if (!TrailComponent->IsActive())
	{
		TrailComponent->Activate(true);
	}
}

void AAcidSpitProjectile::OnProjectileHit(AActor* OtherActor, const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World || World->IsNetClient())
	{
		return;
	}

	if (ACharacter* HitCharacter = Cast<ACharacter>(OtherActor))
	{
		if (!Cast<AZombieActor>(HitCharacter) && !HitCharacter->IsSurvivorDead())
		{
			HitCharacter->TakeZombieDamage(DirectImpactDamage, InstigatorActor ? InstigatorActor : this);
		}
	}

	FVector SpawnLocation = Hit.ImpactPoint.SizeSquared() > SMALL_NUMBER ? Hit.ImpactPoint : GetActorLocation();
	FHitResult GroundHit;
	FCollisionQueryParams GroundParams(this);
	if (OtherActor)
	{
		GroundParams.IgnoreActor = OtherActor;
	}
	if (World->RaycastSingle(
		FRay(SpawnLocation + FVector(0.0f, 0.0f, 0.5f), FVector(0.0f, 0.0f, -1.0f)),
		GroundHit,
		6.0f,
		ECollisionChannel::WorldStatic,
		GroundParams))
	{
		SpawnLocation = GroundHit.ImpactPoint + FVector(0.0f, 0.0f, 0.04f);
	}
	FTransform PoolTransform(FRotator::Identitiy, SpawnLocation, FVector::OneVector);
	AAcidPoolActor* Pool = Cast<AAcidPoolActor>(World->SpawnActorDeferred(AAcidPoolActor::StaticClass(), NAME_None, &PoolTransform));
	if (Pool)
	{
		Pool->ActivatePool(PoolRadius, PoolDuration, InstigatorActor ? InstigatorActor : this);
		World->FinishSpawningActor(Pool);
	}
}
