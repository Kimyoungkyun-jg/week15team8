#pragma once

#include "GameFramework/Actor/ZombieProjectileBase.h"
#include "AcidSpitProjectile.generated.h"

class UParticleSystemComponent;

// Spitter 산성 침 투사체. 충돌 지점에 산성 웅덩이를 생성한다
UCLASS()
class AAcidSpitProjectile : public AZombieProjectileBase
{
	GENERATED_BODY()
public:
	AAcidSpitProjectile();

	void BeginPlay() override;
	void InitializeReplicatedPresentation() override;
	void TickReplicatedPresentation(float DeltaTime) override;

	UParticleSystemComponent* GetTrailComponent() const { return TrailComponent; }
	float GetPoolRadius() const { return PoolRadius; }

protected:
	void OnProjectileHit(AActor* OtherActor, const FHitResult& Hit) override;

private:
	void ActivateTrail();

	// 비행 중 꼬리. 구체 하나만으로는 0.6~1초 비행 동안 눈에 잘 띄지 않는다
	UParticleSystemComponent* TrailComponent = nullptr;

	float PoolRadius = 6.0f;   // 웅덩이 반지름 (m)
	float PoolDuration = 8.0f;
	int32 DirectImpactDamage = 1;
};
