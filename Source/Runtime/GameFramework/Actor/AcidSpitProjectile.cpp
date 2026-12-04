#include "EnginePCH.h"
#include "GameFramework/Actor/AcidSpitProjectile.h"
#include "Collision/HitResult.h"
#include "Engine/World.h"
#include "GameFramework/Actor/AcidPoolActor.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Character.h"

AAcidSpitProjectile::AAcidSpitProjectile()
{
	ConfigureProjectileVisual(
		FVector(0.28f, 0.28f, 0.28f),
		FVector4(0.20f, 0.95f, 0.15f, 1.0f),
		FVector(0.25f, 1.0f, 0.15f),
		3.2f);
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
