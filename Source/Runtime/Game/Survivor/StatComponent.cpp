#include "EnginePCH.h"
#include "Game/Survivor/StatComponent.h"

#include <algorithm>

namespace
{
	int32 ToIndex(EStat Stat) { return static_cast<int32>(Stat); }
}

UStatComponent::UStatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	// 배율 스탯의 기본값. 나머지(속도·감소 스탯)는 보너스만 쓰므로 0
	Base[ToIndex(EStat::MaxHealth)] = GameTuning::DefaultMaxHealth;
	Base[ToIndex(EStat::MoveSpeed)] = 1.0f;   // 배율. 캐릭터가 m/s 값에 곱한다
	Base[ToIndex(EStat::Damage)] = 1.0f;
}

void UStatComponent::SetBase(EStat Stat, float Value)
{
	if (Stat >= EStat::Count) return;
	Base[ToIndex(Stat)] = Value;
}

float UStatComponent::GetBase(EStat Stat) const
{
	if (Stat >= EStat::Count) return 0.0f;
	return Base[ToIndex(Stat)];
}

void UStatComponent::AddModifier(uint32 SourceId, EStat Stat, float Bonus, float Duration)
{
	if (Stat >= EStat::Count) return;

	// 같은 출처 + 같은 스탯이면 교체 (중첩 X, 남은 시간 재시작)
	for (FStatModifier& Modifier : Modifiers)
	{
		if (Modifier.SourceId == SourceId && Modifier.Stat == Stat)
		{
			Modifier.Bonus = Bonus;
			Modifier.TimeLeft = Duration;
			RecalculateBonus();
			return;
		}
	}

	FStatModifier Modifier;
	Modifier.SourceId = SourceId;
	Modifier.Stat = Stat;
	Modifier.Bonus = Bonus;
	Modifier.TimeLeft = Duration;
	Modifiers.Add(Modifier);
	RecalculateBonus();
}

float UStatComponent::GetModifierTimeLeft(uint32 SourceId, EStat Stat) const
{
	for (const FStatModifier& Modifier : Modifiers)
		if (Modifier.SourceId == SourceId && Modifier.Stat == Stat) return Modifier.TimeLeft;
	return 0.0f;
}

void UStatComponent::RemoveSource(uint32 SourceId)
{
	bool bChanged = false;
	for (int32 i = Modifiers.Num() - 1; i >= 0; --i)
	{
		if (Modifiers[i].SourceId == SourceId)
		{
			Modifiers.RemoveAt(static_cast<uint32>(i));
			bChanged = true;
		}
	}
	if (bChanged) RecalculateBonus();
}

void UStatComponent::ClearAll()
{
	Modifiers.Empty();
	RecalculateBonus();
}

float UStatComponent::GetBonus(EStat Stat) const
{
	if (Stat >= EStat::Count) return 0.0f;
	return BonusSum[ToIndex(Stat)];
}

float UStatComponent::Get(EStat Stat) const
{
	return GetBase(Stat) * (1.0f + GetBonus(Stat));
}

float UStatComponent::ApplyTime(EStat Stat, float Seconds) const
{
	const float Scale = 1.0f + GetBonus(Stat);
	if (Scale <= 0.0f) return Seconds;   // 음수 보너스로 0 나누기가 되는 경우 방어
	return Seconds / Scale;
}

float UStatComponent::ApplyReduce(EStat Stat, float Value) const
{
	return Value * std::max(0.0f, 1.0f - GetBonus(Stat));
}

void UStatComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	// TimeLeft가 있는 수정자만 시간이 줄고, 다 되면 제거한다 (0 = 무기한)
	bool bChanged = false;
	for (int32 i = Modifiers.Num() - 1; i >= 0; --i)
	{
		FStatModifier& Modifier = Modifiers[i];
		if (Modifier.TimeLeft <= 0.0f) continue;

		Modifier.TimeLeft -= DeltaTime;
		if (Modifier.TimeLeft <= 0.0f)
		{
			Modifiers.RemoveAt(static_cast<uint32>(i));
			bChanged = true;
		}
	}
	if (bChanged) RecalculateBonus();
}

void UStatComponent::RecalculateBonus()
{
	for (float& Sum : BonusSum) Sum = 0.0f;
	for (const FStatModifier& Modifier : Modifiers)
	{
		BonusSum[ToIndex(Modifier.Stat)] += Modifier.Bonus;
	}
}
