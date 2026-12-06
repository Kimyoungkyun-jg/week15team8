#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "JockeyZombie.generated.h"

struct FHitResult;

// 생존자 머리 위로 뛰어올라 타고, 생존자를 제멋대로 끌고 다니며 피해를 주는 Jockey 특수 좀비.
// UE로 치면 헌터와 같은 AZombieActor 파생이고, 올라탄 동안은 생존자에 붙어 다니는 대신 매 틱 위치를 맞춘다
UCLASS()
class AJockeyZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	AJockeyZombie();

	void Tick(float DeltaTime) override;
	void Landed(const FHitResult& Hit) override;
	void ApplyDamage(int32 DamageAmount, AActor* DamageInstigator) override;
	const char* GetVictimPoseMontage() const override;
	bool TakesHitsForPinnedVictim() const override { return true; }

	bool CanLeap() const;
	void StartLeap();
	void BeginRide(ACharacter* Victim);
	void UpdateRide(float DeltaTime);
	void EndRide();

protected:
	const char* GetSpecialTuningName() const override { return "Jockey"; }
	void ApplySpecialAbilityTuning() override;
	bool IsSpecialAbilityReady() const override { return LeapCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = LeapMinRange; OutMax = LeapMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;

private:
	int32 RideDamage = 1;
	int32 MeleeDamage = 1;
	ACharacter* FindLeapImpactSurvivor() const;
	void SetRideCollision(bool bRiding);

	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhaseLeaping = 1;
	static constexpr int32 PhaseRiding = 2;

	ACharacter* RiddenTarget = nullptr;
	FVector LeapDirection = FVector(1.0f, 0.0f, 0.4f);
	FVector SteerDirection = FVector(1.0f, 0.0f, 0.0f);
	float LeapCooldownTimer = 0.0f;
	float LeapElapsed = 0.0f;
	float RideDamageTimer = 0.0f;
	float SteerTimer = 0.0f;
	bool bLeapLaunched = false;
	bool bRideCollisionSaved = false;
	bool bMovementTickBeforeRide = true;
	uint8 CapsuleCollisionBeforeRide = 0;

	UPROPERTY(EditAnywhere)
	float LeapMinRange = 2.5f;
	UPROPERTY(EditAnywhere)
	float LeapMaxRange = 10.0f;
	UPROPERTY(EditAnywhere)
	float LeapLaunchStrength = 11.0f;
	UPROPERTY(EditAnywhere)
	float LeapHitRadius = 1.6f;
	UPROPERTY(EditAnywhere)
	float LeapCooldown = 6.0f;
	UPROPERTY(EditAnywhere)
	float RideDamageInterval = 1.0f;   // 올라탄 동안 피해 간격
	UPROPERTY(EditAnywhere)
	float SteerChangeMin = 0.6f;       // 끌고 가는 방향을 바꾸는 간격 (무작위)
	UPROPERTY(EditAnywhere)
	float SteerChangeMax = 1.4f;
	// 올라탄 동안 자키 루트가 생존자 목보다 얼마나 아래에 있는가(m). Rochelle(목 1.31m)에서 기존 위치(발 + 0.85)와 같아지는 값
	UPROPERTY(EditAnywhere)
	float RideRootBelowVictimNeck = 0.46f;
	// 생존자 앞(+)·뒤(-)로 얼마나 밀어 앉히는가(m)
	UPROPERTY(EditAnywhere)
	float RideForwardOffset = 0.0f;
};
