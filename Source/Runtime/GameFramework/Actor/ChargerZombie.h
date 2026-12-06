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
	const char* GetVictimPoseMontage() const override;
	bool AlignsVictimMeshToSelf() const override { return true; }
	// 생존자 Charger_Carried·Charger_pounded 클립은 차저 클립 기준 180° 돌아 있다.
	// 돌려야 차저 큰 오른손이 생존자 몸(골반·가슴)을 쥔다 (뼈 위치로 확인: 돌리면 0.3m, 안 돌리면 1.5m)
	float GetVictimMeshYawOffset() const override { return 180.0f; }
	// 돌진·내리찍기 중에는 총알·다른 충격에 밀리지 않는다 (밀리면 붙잡은 생존자와 자세가 어긋난다)
	void LaunchCharacter(const FVector& Direction, float Strength) override;
	// 옆으로 날려 보낸 생존자가 가는 방향에 벽이 가까우면 벽에 부딪힌 큰 피해를 준다
	void BowlSurvivor(ACharacter* Survivor);

protected:
	const char* GetSpecialTuningName() const override { return "Charger"; }
	void ApplySpecialAbilityTuning() override;
	bool IsSpecialAbilityReady() const override { return ChargeCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = ChargeMinRange; OutMax = ChargeMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;

private:
	int32 CarryDamage = 1;
	int32 PummelDamage = 1;
	int32 HeavyMeleeDamage = 2;
	float PummelFallbackInterval = 2.0f;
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
	FVector SlamAnchorLocation = FVector::ZeroVector;   // 내리찍기 시작 때 차저 위치 (끝날 때까지 고정)
	float SlamAnchorYaw = 0.0f;
	FVector SlamVictimLocation = FVector::ZeroVector;   // 내리찍기 시작 때 생존자 위치 (다른 좀비에게 밀리지 않게 고정)
	void HoldSlamPose();
	float PummelTimer = 0.0f;
	float NormalWalkSpeed = 440.0f;
	float ApproachSpeedScale = 0.55f;   // 돌진하지 않고 다가갈 때 NormalWalkSpeed에 곱한다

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
	UPROPERTY(EditAnywhere)
	int32 WallImpactDamage = 15;      // 벽에 들이받혔을 때 피해
	UPROPERTY(EditAnywhere)
	int32 BowlDamage = 5;             // 돌진에 치였을 때 피해
	UPROPERTY(EditAnywhere)
	float BowlLaunchStrength = 13.0f;
	UPROPERTY(EditAnywhere)
	float BowlStaggerTime = 1.6f;      // 날아간 뒤 일어나지 못하는 시간
	UPROPERTY(EditAnywhere)
	float BowlWallCheckDistance = 2.5f;
};
