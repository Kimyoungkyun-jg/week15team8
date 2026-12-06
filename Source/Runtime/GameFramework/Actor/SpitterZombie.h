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
	bool IsSpecialAbilityReady() const override { return SpitCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = SpitMinRange; OutMax = SpitMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;
	// L4D처럼 죽으면 몸이 터져 연기로 사라진다
	bool UsesDeathBurst() const override { return true; }

private:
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
	float SpitSpeed = 16.0f;
	UPROPERTY(EditAnywhere)
	float SpitCooldown = 7.0f;
};
