#include "EnginePCH.h"
#include "Game/Survivor/StatComponent.h"

UStatComponent::UStatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UStatComponent::SetBase(EStat Stat, float Value)
{
	// TODO
}

float UStatComponent::GetBase(EStat Stat) const
{
	// TODO
	return 0.0f;
}

void UStatComponent::AddModifier(uint32 SourceId, EStat Stat, float Bonus, float Duration)
{
	// TODO 같은 SourceId + Stat이면 교체, 아니면 추가. 그 뒤 RecalculateBonus
}

void UStatComponent::RemoveSource(uint32 SourceId)
{
	// TODO
}

void UStatComponent::ClearAll()
{
	// TODO
}

float UStatComponent::GetBonus(EStat Stat) const
{
	// TODO
	return 0.0f;
}

float UStatComponent::Get(EStat Stat) const
{
	// TODO Base * (1 + Σ)
	return GetBase(Stat);
}

float UStatComponent::ApplyTime(EStat Stat, float Seconds) const
{
	// TODO Seconds / (1 + Σ)
	return Seconds;
}

float UStatComponent::ApplyReduce(EStat Stat, float Value) const
{
	// TODO Value * max(0, 1 - Σ)
	return Value;
}

void UStatComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	// TODO TimeLeft가 있는 수정자 시간 감소, 다 되면 제거 후 RecalculateBonus
}

void UStatComponent::RecalculateBonus()
{
	// TODO
}
