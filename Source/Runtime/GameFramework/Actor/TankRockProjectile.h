#pragma once

#include "GameFramework/Actor/ZombieProjectileBase.h"
#include "TankRockProjectile.generated.h"

// Tank 바위 투사체. 충돌 시 범위 피해와 넉백을 적용한다
UCLASS()
class ATankRockProjectile : public AZombieProjectileBase
{
	GENERATED_BODY()
public:
	ATankRockProjectile();

protected:
	void OnProjectileHit(AActor* OtherActor, const FHitResult& Hit) override;

private:
	int32 ImpactDamage = 2;
	float ImpactSplashRadius = 2.4f;
	float KnockbackStrength = 12.0f;
};
