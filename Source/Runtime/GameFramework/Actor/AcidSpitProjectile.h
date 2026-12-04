#pragma once

#include "GameFramework/Actor/ZombieProjectileBase.h"
#include "AcidSpitProjectile.generated.h"

// Spitter 산성 침 투사체. 충돌 지점에 산성 웅덩이를 생성한다
UCLASS()
class AAcidSpitProjectile : public AZombieProjectileBase
{
	GENERATED_BODY()
public:
	AAcidSpitProjectile();

protected:
	void OnProjectileHit(AActor* OtherActor, const FHitResult& Hit) override;

private:
	float PoolRadius = 3.2f;
	float PoolDuration = 8.0f;
	int32 DirectImpactDamage = 1;
};
