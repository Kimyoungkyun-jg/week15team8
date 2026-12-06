#include "EnginePCH.h"
#include "GameFramework/Actor/TankRockProjectile.h"
#include "Game/GameTuningLua.h"
#include "Collision/HitResult.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Character.h"
#include <cmath>

ATankRockProjectile::ATankRockProjectile()
{
	if (GetRootComponent())
	{
		GetRootComponent()->SetCollisionRadiusOverride(0.45f);
	}
	ConfigureProjectileVisual(
		FVector(0.75f, 0.68f, 0.62f),
		FVector4(0.38f, 0.35f, 0.32f, 1.0f),
		FVector(0.0f, 0.0f, 0.0f),
		0.0f);
}

void ATankRockProjectile::OnProjectileHit(AActor* OtherActor, const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (!World || World->IsNetClient() || !World->GetPersistentLevel())
	{
		return;
	}
	ImpactDamage = static_cast<int32>(std::lround(GameTuningLua::GetSpecialZombieValue(
		"Tank", "RockImpactDamage", static_cast<float>(ImpactDamage))));
	ImpactSplashRadius = GameTuningLua::GetSpecialZombieValue("Tank", "RockSplashRadius", ImpactSplashRadius);
	KnockbackStrength = GameTuningLua::GetSpecialZombieValue("Tank", "RockKnockbackStrength", KnockbackStrength);

	const FVector ImpactLocation = Hit.ImpactPoint.SizeSquared() > SMALL_NUMBER ? Hit.ImpactPoint : GetActorLocation();
	const float SplashRadiusSq = ImpactSplashRadius * ImpactSplashRadius;
	AActor* ValidInstigator = (InstigatorActor && !World->IsPendingDestroy(InstigatorActor)) ? InstigatorActor : this;

	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Survivor = Cast<ACharacter>(Actor);
		if (!IsValid(Survivor) || Cast<AZombieActor>(Survivor) || Survivor->IsSurvivorDead())
		{
			continue;
		}

		const FVector ToSurvivor = Survivor->GetActorLocation() - ImpactLocation;
		const bool bDirectHit = (Survivor == OtherActor);
		if (!bDirectHit && ToSurvivor.SizeSquared() > SplashRadiusSq)
		{
			continue;
		}

		Survivor->TakeZombieDamage(ImpactDamage, ValidInstigator);
		if (!Survivor->IsSurvivorDead())
		{
			FVector KnockDir = ToSurvivor;
			KnockDir.Z = 0.0f;
			KnockDir = KnockDir.GetSafeNormal();
			if (KnockDir.SizeSquared() <= SMALL_NUMBER)
			{
				KnockDir = FVector(1.0f, 0.0f, 0.0f);
			}
			KnockDir = (KnockDir + FVector(0.0f, 0.0f, 0.35f)).GetSafeNormal();
			Survivor->LaunchCharacter(KnockDir, KnockbackStrength);
		}
	}
}
