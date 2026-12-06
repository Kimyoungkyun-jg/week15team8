#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "HunterZombie.generated.h"

struct FHitResult;

// 도약 후 생존자를 제압해 연속 피해를 주는 Hunter 특수 좀비
UCLASS()
class AHunterZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	AHunterZombie();

	void Tick(float DeltaTime) override;
	void Landed(const FHitResult& Hit) override;
	void ApplyDamage(int32 DamageAmount, AActor* DamageInstigator) override;

	bool CanPounce() const;
	void StartPounce();
	void BeginPin(ACharacter* Victim);
	void UpdatePinDamage(float DeltaTime);
	void EndPin();
	// 공중에서 도약 몽타주 끝 자세를 착지할 때까지 유지한다
	void HoldPounceAirPose();
	const char* GetVictimPoseMontage() const override;
	bool TakesHitsForPinnedVictim() const override { return true; }
	bool AlignsVictimMeshToSelf() const override { return true; }

protected:
	const char* GetSpecialTuningName() const override { return "Hunter"; }
	void ApplySpecialAbilityTuning() override;
	bool IsSpecialAbilityReady() const override { return PounceCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = PounceMinRange; OutMax = PounceMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;

private:
	int32 PinDamage = 1;
	int32 MeleeDamage = 1;
	float PinDamageInterval = 1.1f;
	ACharacter* FindPounceImpactSurvivor() const;

	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhasePouncing = 1;
	static constexpr int32 PhasePinning = 2;

	ACharacter* PinnedTarget = nullptr;
	FVector PounceLaunchDirection = FVector(1.0f, 0.0f, 0.4f);
	float PounceCooldownTimer = 0.0f;
	float PounceAirElapsed = 0.0f;
	float PinDamageTimer = 0.0f;
	bool bPounceLaunched = false;

	UPROPERTY(EditAnywhere)
	float PounceMinRange = 3.5f;
	UPROPERTY(EditAnywhere)
	float PounceMaxRange = 14.0f;
	UPROPERTY(EditAnywhere)
	float PounceLaunchStrength = 13.5f;
	UPROPERTY(EditAnywhere)
	float PounceHitRadius = 1.9f;
	UPROPERTY(EditAnywhere)
	float PounceCooldown = 5.0f;
};
