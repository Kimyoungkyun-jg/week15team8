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
	float PoolRadius = 2.0f;   // 웅덩이 반지름 (m). 3.2m(지름 6.4m)는 생존자 무리를 한 번에 덮어 너무 넓었다
	float PoolDuration = 8.0f;
	int32 DirectImpactDamage = 1;
};
