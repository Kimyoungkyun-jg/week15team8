#pragma once

#include "GameFramework/Actor.h"
#include "AcidPoolActor.generated.h"

class UParticleSystemComponent;
class UPointLightComponent;
class ACharacter;

// Spitter 산성 웅덩이 액터. 범위 내 생존자에게 주기적 피해를 준다
UCLASS()
class AAcidPoolActor : public AActor
{
	GENERATED_BODY()
public:
	AAcidPoolActor();

	void BeginPlay() override;
	void InitializeReplicatedPresentation() override;
	void TickReplicatedPresentation(float DeltaTime) override;
	void Tick(float DeltaTime) override;
	void EndPlay() override;

	void ActivatePool(float InRadius, float InDuration, AActor* InInstigator);
	bool IsPoolActive() const { return bPoolActive; }
	float GetPoolRadius() const { return PoolRadius; }

	UFUNCTION()
	void OnRep_PoolState();

private:
	void UpdatePoolPresentation();
	void UpdateLightPulse(float DeltaTime);
	void ClearAllPoolEffects();
	uint32 GetPoolEffectSourceId() const;

	UParticleSystemComponent* PoolParticleComponent = nullptr;
	UPointLightComponent* PoolLightComponent = nullptr;
	AActor* InstigatorActor = nullptr;

	UPROPERTY(ReplicatedUsing=OnRep_PoolState)
	bool bPoolActive = false;
	UPROPERTY(ReplicatedUsing=OnRep_PoolState)
	float PoolRadius = 6.0f;   // SpitterAcidPool.particle 스프라이트 크기가 이 반지름에 맞춰져 있다

	float RemainingDuration = 8.0f;
	float VisualElapsed = 0.0f;
	float DamageInterval = 0.5f;
	int32 DamagePerTick = 3;   // 체력 100 기준 초당 6
	// 생존자(ASurvivorCharacter)는 상태 컴포넌트가 없어 직접 피해를 준다. 웅덩이 안에 있는 동안 쌓이는 시간
	TMap<ACharacter*, float> DamageTimers;
};
