#pragma once

#include "Game/Survivor/HealthComponent.h"
#include "SurvivorHealthComponent.generated.h"

class UStatComponent;

// 생존자 체력. 임시 체력, 빈사, 부활을 다룬다.
//
// 피해 순서 (ApplyDamage)
//   1. KillVolume이면 바로 사망
//   2. 아군 사격(Survivor)이면 × FriendlyFireScale (자기 피해 포함)
//   3. 받는 피해 스탯 적용 (감소 공식)
//   4. Alive:  체력부터 깎고, 체력이 0이 되면 남은 피해는 임시 체력에서 깎는다.
//              둘 다 0이면 빈사 (낙하 피해도 빈사)
//      Downed: 빈사 체력을 깎는다. 0이면 사망
//   5. OnDamaged 호출 (상호작용 취소 판정은 받는 쪽이 Source로 한다)
UCLASS()
class USurvivorHealthComponent : public UHealthComponent
{
	GENERATED_BODY()

public:
	USurvivorHealthComponent();

	virtual void ApplyDamage(const FDamageInfo& Info) override;
	virtual float GetMaxHealth() const override;   // UStatComponent의 MaxHealth, 없으면 기본 100
	virtual bool IsDead() const override { return State == ELifeState::Dead; }

	// 회복 키트: 체력 + Amount. 체력 + 임시 체력이 최대를 넘으면 넘친 만큼 임시 체력을 깎는다.
	void Heal(float Amount);
	// 진통제·아드레날린: 임시 체력 + Amount. 체력 + 임시 체력이 최대를 넘으면 넘친 만큼 버린다.
	void AddTempHealth(float Amount);

	void Revive();                       // 체력 1, 임시 체력 19, Alive
	void SetBeingRevived(bool bValue);   // 일으키는 동안 빈사 체력이 줄지 않는다
	void Kill();                         // 사망 트리거
	void ResetForRespawn();              // 부활: 체력 최대, 임시 0, Alive
	// 디버그: 켜면 모든 피해를 무시한다
	void SetGodMode(bool bValue) { bGodMode = bValue; }
	bool IsGodMode() const { return bGodMode; }
	void RestoreForTravel(float InHealth, float InTempHealth);   // 이전 맵의 체력으로 Alive 시작 (최대치로 자른다)

	ELifeState GetState() const { return State; }
	bool IsDowned() const { return State == ELifeState::Downed; }
	bool IsBeingRevived() const { return bBeingRevived; }   // 한 번에 한 사람만 일으킨다
	void ApplyPresentation(ELifeState Life, float InHealth, float InMaxHealth, float InTempHealth, float InDownedHealth, bool bInBeingRevived)
	{
		State = Life;
		Health = InHealth;
		MaxHealth = InMaxHealth;
		TempHealth = InTempHealth;
		DownedHealth = InDownedHealth;
		bBeingRevived = bInBeingRevived;
	}
	float GetTempHealth() const { return TempHealth; }
	float GetDownedHealth() const { return DownedHealth; }
	float GetTotalHealth() const { return Health + TempHealth; }   // 저체력 감속 판정용

	std::function<void()> OnDowned;
	std::function<void()> OnRevived;
	// 사망은 부모의 OnDied를 쓴다.

	virtual void TickComponent(float DeltaTime) override;  // 임시 체력 −1/초, 빈사 체력 −2/초

protected:
	void BeginPlay() override;

private:
	void EnterDowned();
	UStatComponent* GetStats() const;   // 같은 액터의 UStatComponent

	ELifeState State = ELifeState::Alive;
	float TempHealth = 0.0f;
	float DownedHealth = 0.0f;
	bool bBeingRevived = false;
	bool bGodMode = false;
	bool bRestoredForTravel = false;
};
