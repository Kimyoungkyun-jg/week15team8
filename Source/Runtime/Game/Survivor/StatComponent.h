#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include "StatComponent.generated.h"

// 스탯 하나에 걸린 보너스. Duration이 0이면 RemoveSource 전까지 유지된다.
struct FStatModifier
{
	uint32 SourceId = 0;
	EStat Stat = EStat::MaxHealth;
	float Bonus = 0.0f;         // 0.2 = +20%
	float TimeLeft = 0.0f;      // 0 = 무기한
};

// 캐릭터 스탯. 증강·아이템·앉기 같은 효과를 수정자로 받아 합산한다.
// 계산 방식은 EStat의 구간을 따른다.
//   배율: Base * (1 + Σ)              → Get
//   속도: Seconds / (1 + Σ)           → ApplyTime
//   감소: Value * max(0, 1 - Σ)       → ApplyReduce
UCLASS()
class UStatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStatComponent();

	void SetBase(EStat Stat, float Value);
	float GetBase(EStat Stat) const;

	// 같은 SourceId + Stat이 이미 있으면 교체한다 (효과 중첩 X, 남은 시간 재시작).
	void AddModifier(uint32 SourceId, EStat Stat, float Bonus, float Duration = 0.0f);
	void RemoveSource(uint32 SourceId);
	float GetModifierTimeLeft(uint32 SourceId, EStat Stat) const;
	void ClearAll();                                   // 사망 시

	float GetBonus(EStat Stat) const;                  // 해당 스탯 보너스의 합
	float Get(EStat Stat) const;                       // 배율 스탯
	float ApplyTime(EStat Stat, float Seconds) const;  // 속도 스탯
	float ApplyReduce(EStat Stat, float Value) const;  // 감소 스탯

	virtual void TickComponent(float DeltaTime) override;  // 시간이 다 된 수정자 제거

private:
	void RecalculateBonus();

	float Base[static_cast<int32>(EStat::Count)] = {};
	float BonusSum[static_cast<int32>(EStat::Count)] = {};
	TArray<FStatModifier> Modifiers;
};
