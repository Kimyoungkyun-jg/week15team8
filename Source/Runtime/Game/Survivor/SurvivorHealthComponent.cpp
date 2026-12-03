#include "EnginePCH.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/StatComponent.h"

USurvivorHealthComponent::USurvivorHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void USurvivorHealthComponent::ApplyDamage(const FDamageInfo& Info)
{
	// TODO 헤더 주석의 피해 순서대로
}

float USurvivorHealthComponent::GetMaxHealth() const
{
	// TODO UStatComponent::Get(EStat::MaxHealth)
	return GameTuning::DefaultMaxHealth;
}

void USurvivorHealthComponent::Heal(float Amount)
{
	// TODO
}

void USurvivorHealthComponent::AddTempHealth(float Amount)
{
	// TODO
}

void USurvivorHealthComponent::Revive()
{
	// TODO 체력 ReviveHealth, 임시 ReviveTempHealth, Alive, OnRevived
}

void USurvivorHealthComponent::SetBeingRevived(bool bValue)
{
	bBeingRevived = bValue;
}

void USurvivorHealthComponent::Kill()
{
	// TODO State = Dead, Die()
}

void USurvivorHealthComponent::ResetForRespawn()
{
	// TODO
}

void USurvivorHealthComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	// TODO Alive: 임시 체력 감소 / Downed: 일으키는 중이 아니면 빈사 체력 감소, 0이면 사망
}

void USurvivorHealthComponent::EnterDowned()
{
	// TODO State = Downed, DownedHealth = DownedMaxHealth, OnDowned
}

UStatComponent* USurvivorHealthComponent::GetStats() const
{
	// TODO 같은 액터의 UStatComponent 찾기
	return nullptr;
}
