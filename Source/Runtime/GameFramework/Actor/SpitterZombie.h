#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "SpitterZombie.generated.h"

// 원거리에서 산성 침을 발사해 산성 웅덩이를 남기는 Spitter 특수 좀비
UCLASS()
class ASpitterZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	ASpitterZombie();

	void Tick(float DeltaTime) override;

	bool CanSpit() const;
	void Spit();

protected:
	const char* GetSpecialTuningName() const override { return "Spitter"; }
	void ApplySpecialAbilityTuning() override;
	bool IsSpecialAbilityReady() const override { return SpitCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = SpitMinRange; OutMax = SpitMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	// 다른 특수 감염자에게 붙잡힌 생존자가 사거리 안에 있으면 그쪽을 노린다 (못 움직이는 과녁)
	ACharacter* FindTarget() override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;
	// 죽으면 그 자리 바닥에 산성 웅덩이를 남긴다
	void OnDeath(AActor* Killer) override;

private:
	int32 MeleeDamage = 1;
	void SpawnDeathAcidPool();

	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhaseSpitting = 1;
	static constexpr int32 PhaseMelee = 2;

	float SpitCooldownTimer = 0.0f;
	float AbilityElapsed = 0.0f;

	UPROPERTY(EditAnywhere)
	float SpitMinRange = 3.0f;
	UPROPERTY(EditAnywhere)
	float SpitMaxRange = 18.0f;
	UPROPERTY(EditAnywhere)
	float SpitHorizontalSpeed = 10.0f;   // 비행 시간 = 수평 거리 / 이 값 (아래 범위로 자른다)
	UPROPERTY(EditAnywhere)
	float SpitMinFlightTime = 0.55f;
	UPROPERTY(EditAnywhere)
	float SpitMaxFlightTime = 1.1f;
	UPROPERTY(EditAnywhere)
	float SpitGravityScale = 1.0f;
	UPROPERTY(EditAnywhere)
	float SpitCooldown = 7.0f;
	UPROPERTY(EditAnywhere)
	float DeathPoolRadius = 2.5f;
	UPROPERTY(EditAnywhere)
	float DeathPoolDuration = 6.0f;
};
