#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "Containers/Set.h"
#include "ChargerZombie.generated.h"

// 직선 돌진으로 대상을 붙잡거나 밀치고 벽 충돌 시 내려찍는 Charger 특수 좀비
UCLASS()
class AChargerZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	AChargerZombie();

	void Tick(float DeltaTime) override;
	void ApplyDamage(int32 DamageAmount, AActor* DamageInstigator) override;

	bool CanCharge() const;
	void StartCharge();
	void UpdateCharge(float DeltaTime);
	void OnChargeCollision(AActor* HitActor);
	void FinishCharge(bool bSlamVictim);

protected:
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;

private:
	void ReleaseCarriedVictim();

	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhaseCharging = 1;
	static constexpr int32 PhaseSlamming = 2;
	static constexpr int32 PhasePummeling = 3;

	ACharacter* CarriedTarget = nullptr;
	TSet<AActor*> BowledActors;
	FVector ChargeDirection = FVector(1.0f, 0.0f, 0.0f);
	float ChargeCooldownTimer = 0.0f;
	float ChargeElapsed = 0.0f;
	float SlamElapsed = 0.0f;
	float PummelTimer = 0.0f;
	float NormalWalkSpeed = 440.0f;

	UPROPERTY(EditAnywhere)
	float ChargeMinRange = 4.0f;
	UPROPERTY(EditAnywhere)
	float ChargeMaxRange = 16.0f;
	UPROPERTY(EditAnywhere)
	float ChargeSpeed = 950.0f;
	UPROPERTY(EditAnywhere)
	float MaxChargeDuration = 2.0f;
	UPROPERTY(EditAnywhere)
	float ChargeCooldown = 7.0f;
};
