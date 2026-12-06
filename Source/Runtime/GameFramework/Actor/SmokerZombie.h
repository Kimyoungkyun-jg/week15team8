#pragma once

#include "GameFramework/Actor/ZombieActor.h"
#include "SmokerZombie.generated.h"

class UStaticMeshComponent;

// 원거리에서 혀로 생존자를 속박하고 끌어당기는 Smoker 특수 좀비
UCLASS()
class ASmokerZombie : public AZombieActor
{
	GENERATED_BODY()
public:
	ASmokerZombie();

	void InitializeReplicatedPresentation() override;
	void TickReplicatedPresentation(float DeltaTime) override;
	void Tick(float DeltaTime) override;
	void ApplyDamage(int32 DamageAmount, AActor* DamageInstigator) override;

	bool CanFireTongue() const;
	void FireTongue();
	void UpdateTongueExtension(float DeltaTime);
	void UpdateTongueRetraction(float DeltaTime);
	void UpdateTonguePull(float DeltaTime);
	void BreakTongue(bool bPlayReleaseMontage);
	void UpdateTongueVisual();
	const char* GetVictimPoseMontage() const override;
	// 검증용: 혀가 그려지고 있으면 혀끝(메시 X=1 지점)의 월드 위치를 돌려준다
	bool GetTongueVisualTip(FVector& OutTip) const;

protected:
	const char* GetSpecialTuningName() const override { return "Smoker"; }
	void ApplySpecialAbilityTuning() override;
	bool IsSpecialAbilityReady() const override { return TongueCooldownTimer <= 0.0f; }
	void GetSpecialAbilityRange(float& OutMin, float& OutMax) const override { OutMin = TongueMinRange; OutMax = TongueMaxRange; }
	void UpdateMovement(float DeltaTime) override;
	void TryPrimaryAttack(float DeltaTime) override;
	void OnAbilityNotify(const FString& NotifyName) override;
	void OnAbilityStateReplicated() override;
	void ReleaseActiveAbilityEffects() override;
	void ResetPooledAbilityState() override;
	// 죽으면 몸이 터져 연기로 사라진다
	bool UsesDeathBurst() const override { return true; }

private:
	int32 DragDamage = 1;
	int32 MeleeDamage = 1;
	int32 GrabDamage = 1;
	float GrabDamageInterval = 1.2f;
	bool HasLineOfSightTo(const ACharacter* Candidate) const;
	FVector GetTongueOrigin() const;
	ACharacter* FindCharacterHitByTongue(const FVector& Origin, const FVector& Direction, float Length, float& OutHitDistance) const;
	bool IsHoldingTargetPhase() const { return AbilityPhase == PhaseGrabbing || AbilityPhase == PhaseDragging || AbilityPhase == PhaseChoking; }

	static constexpr int32 PhaseIdle = 0;
	static constexpr int32 PhaseAntic = 1;
	static constexpr int32 PhaseGrabbing = 2;
	static constexpr int32 PhaseDragging = 3;
	static constexpr int32 PhaseExtending = 4;
	static constexpr int32 PhaseRetracting = 5;
	static constexpr int32 PhaseChoking = 6;     // 바로 앞까지 끌고 와서 혀로 조르며 할퀸다 (L4D2 tongue_attack_incap_survivor_idle)

	UStaticMeshComponent* TongueBeamComponent = nullptr;
	ACharacter* GrabbedTarget = nullptr;
	float TongueCooldownTimer = 0.0f;
	float AbilityElapsed = 0.0f;
	float DragDamageTimer = 0.0f;   // 끌고 가는 동안 피해 간격
	FVector TongueLaunchDirection = FVector(1.0f, 0.0f, 0.0f);
	float CurrentTongueLength = 0.0f;

	UPROPERTY(Replicated)
	FVector ReplicatedTongueDirection = FVector(1.0f, 0.0f, 0.0f);
	UPROPERTY(Replicated)
	float ReplicatedTongueLength = 0.0f;

	UPROPERTY(EditAnywhere)
	float TongueMinRange = 2.5f;
	UPROPERTY(EditAnywhere)
	float TongueMaxRange = 18.0f;
	UPROPERTY(EditAnywhere)
	float TongueBreakDistance = 22.0f;
	UPROPERTY(EditAnywhere)
	float TongueExtendSpeed = 16.0f;
	UPROPERTY(EditAnywhere)
	float TongueRetractSpeed = 24.0f;
	UPROPERTY(EditAnywhere)
	float TongueHitRadius = 0.24f;
	UPROPERTY(EditAnywhere)
	float TonguePullSpeed = 4.5f;
	UPROPERTY(EditAnywhere)
	float TongueCooldown = 6.0f;
	UPROPERTY(EditAnywhere)
	float TongueMissCooldown = 2.5f;
	UPROPERTY(EditAnywhere)
	float ChokeStartDistance = 1.7f;    // 생존자가 이 거리(수평, m)까지 끌려오면 조르기로 바꾼다
	UPROPERTY(EditAnywhere)
	float DragDamageInterval = 1.0f;
	UPROPERTY(EditAnywhere)
	float ChokeDamageInterval = 0.5f;   // 조르며 할퀴는 동안은 더 빨리 피해를 준다
};
