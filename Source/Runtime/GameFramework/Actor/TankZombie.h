#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "TankZombie.generated.h"

// 강력한 범위 근접 타격과 바위 투척 능력을 가진 Tank 특수 좀비
UCLASS()
class ATankZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	ATankZombie();

	void Tick(float DeltaTime) override;

	void ChooseAttack();
	void StartMelee();
	void ApplyMeleeHit();
	void ThrowRock();

protected:
	const char* GetSpecialTuningName() const override { return "Tank"; }
	void ApplySpecialAbilityTuning() override;
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;

private:
	int32 MeleeDamage = 2;
	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhaseMelee = 1;
	static constexpr int32 PhaseThrowingRock = 2;
	static constexpr int32 PhaseRoaring = 3;

	float RockCooldownTimer = 0.0f;
	float AbilityElapsed = 0.0f;
	bool bHasRoared = false;

	UPROPERTY(EditAnywhere)
	float RockMinRange = 5.5f;
	UPROPERTY(EditAnywhere)
	float RockMaxRange = 22.0f;
	UPROPERTY(EditAnywhere)
	float RockThrowSpeed = 20.0f;
	UPROPERTY(EditAnywhere)
	float RockCooldown = 6.5f;
	UPROPERTY(EditAnywhere)
	float MeleeHitRange = 3.4f;
	UPROPERTY(EditAnywhere)
	float MeleeKnockbackStrength = 14.0f;
};
