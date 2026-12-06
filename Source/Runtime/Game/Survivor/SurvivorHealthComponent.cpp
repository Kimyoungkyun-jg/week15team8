#include "EnginePCH.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Engine/Level.h"
#include "Engine/World.h"

#include <algorithm>
#include <limits>

namespace
{
	ASurvivorCharacter* FindHumanShield(const ASurvivorCharacter& Victim)
	{
		const UWorld* World = Victim.GetWorld();
		if (!World || !World->HasAuthority() || !Victim.GetController()) return nullptr;

		ASurvivorCharacter* Shield = nullptr;
		float ClosestDistance = std::numeric_limits<float>::max();
		for (const ULevel* Level : World->GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
			{
				auto* Teammate = Cast<ASurvivorCharacter>(Actor);
				if (!Teammate || Teammate == &Victim || !Teammate->GetController() ||
					Teammate->GetLifeState() != ELifeState::Alive || !Teammate->HasAugment(EEscapeAugment::HumanShield)) continue;
				const float Distance = (Teammate->GetActorLocation() - Victim.GetActorLocation()).SizeSquared();
				if (Distance < ClosestDistance)
				{
					Shield = Teammate;
					ClosestDistance = Distance;
				}
			}
		}
		return Shield;
	}
}

USurvivorHealthComponent::USurvivorHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void USurvivorHealthComponent::BeginPlay()
{
	const float RestoredHealth = Health;
	Super::BeginPlay();
	// 서버는 새 폰의 첫 복제 전에 상태를 복원하므로 기본 체력으로 덮지 않는다.
	if (bRestoredForTravel) Health = RestoredHealth;
	bRestoredForTravel = false;
}

void USurvivorHealthComponent::ApplyDamage(const FDamageInfo& Info)
{
	if (State == ELifeState::Dead) return;
	if (bGodMode) return;   // 디버그 무적

	// 1. 맵 사망 트리거는 즉시 사망
	if (Info.Source == EDamageSource::KillVolume)
	{
		Kill();
		return;
	}

	// 2. 아군 사격 (자기 피해 포함)
	FDamageInfo Scaled = Info;
	if (Scaled.Source == EDamageSource::Survivor)
		Scaled.Amount *= GameTuning::FriendlyFireScale;

	// 3. 받는 피해 스탯과 인간 방패의 팀원 피해 분담
	if (Scaled.Source != EDamageSource::Augment)
	{
		if (UStatComponent* Stats = GetStats())
			Scaled.Amount = Stats->ApplyReduce(EStat::DamageTaken, Scaled.Amount);
		if (const auto* Victim = Cast<ASurvivorCharacter>(GetOwner()); Victim && Scaled.Amount > 0.0f)
		{
			if (ASurvivorCharacter* Shield = FindHumanShield(*Victim))
			{
				const float AbsorbedDamage = Scaled.Amount * 0.4f;
				Scaled.Amount -= AbsorbedDamage;
				Shield->GetHealth()->ApplyDamage({ AbsorbedDamage, EDamageSource::Augment, Info.Instigator });
			}
		}
	}

	if (Scaled.Amount <= 0.0f) return;

	// 4. 체력 차감
	bool bShouldDown = false;
	bool bShouldDie = false;
	if (State == ELifeState::Alive)
	{
		// 체력부터 깎는다. 단 임시 체력이 남아 있으면 체력은 1까지만 깎고 (원래 1보다 낮았으면 그 값까지),
		// 남은 피해는 임시 체력에서, 임시 체력이 0이 되면 마지막 남은 체력에서 깎는다
		float Remaining = Scaled.Amount;
		const float HealthFloor = TempHealth > 0.0f ? std::min(Health, GameTuning::TempHealthKeepHealth) : 0.0f;
		const float FromHealth = std::min(Health - HealthFloor, Remaining);
		Health -= FromHealth;
		Remaining -= FromHealth;

		const float FromTemp = std::min(TempHealth, Remaining);
		TempHealth -= FromTemp;
		Remaining -= FromTemp;

		Health = std::max(0.0f, Health - Remaining);

		// 둘 다 0이면 빈사 (낙하 피해도 빈사, 사망 X)
		bShouldDown = Health <= 0.0f && TempHealth <= 0.0f;
	}
	else // Downed
	{
		DownedHealth = std::max(0.0f, DownedHealth - Scaled.Amount);
		bShouldDie = DownedHealth <= 0.0f;
	}

	// 5. 피해 알림 (상태 전환 전에 호출)
	if (OnDamaged) OnDamaged(Scaled);

	if (bShouldDown) EnterDowned();
	else if (bShouldDie) Kill();
}

float USurvivorHealthComponent::GetMaxHealth() const
{
	if (GetWorld() && GetWorld()->IsNetClient()) return Super::GetMaxHealth();
	if (UStatComponent* Stats = GetStats())
		return Stats->Get(EStat::MaxHealth);
	return GameTuning::DefaultMaxHealth;
}

void USurvivorHealthComponent::Heal(float Amount)
{
	if (State != ELifeState::Alive || Amount <= 0.0f) return;

	const float Max = GetMaxHealth();
	Health = std::min(Health + Amount, Max);

	// 체력 + 임시 체력이 최대를 넘으면 넘친 만큼 임시 체력을 깎는다
	const float Overflow = Health + TempHealth - Max;
	if (Overflow > 0.0f)
		TempHealth = std::max(0.0f, TempHealth - Overflow);
}

void USurvivorHealthComponent::AddTempHealth(float Amount)
{
	if (State != ELifeState::Alive || Amount <= 0.0f) return;

	// 체력 + 임시 체력이 최대를 넘으면 넘친 만큼 버린다
	const float Max = GetMaxHealth();
	TempHealth = std::min(TempHealth + Amount, std::max(0.0f, Max - Health));
}

void USurvivorHealthComponent::Revive()
{
	if (State != ELifeState::Downed) return;

	Health = GameTuning::ReviveHealth;
	TempHealth = GameTuning::ReviveTempHealth;
	DownedHealth = 0.0f;
	State = ELifeState::Alive;
	bBeingRevived = false;

	if (OnRevived) OnRevived();
}

void USurvivorHealthComponent::SetBeingRevived(bool bValue)
{
	bBeingRevived = bValue;
}

void USurvivorHealthComponent::Kill()
{
	if (State == ELifeState::Dead) return;

	State = ELifeState::Dead;
	bBeingRevived = false;
	Die();
}

void USurvivorHealthComponent::RestoreForTravel(float InHealth, float InTempHealth)
{
	ResetForRespawn();
	const float Max = std::max(0.0f, GetMaxHealth());
	Health = std::clamp(InHealth, 0.0f, Max);
	TempHealth = std::clamp(InTempHealth, 0.0f, Max - Health);
	bRestoredForTravel = !HasBegunPlay();
}

void USurvivorHealthComponent::ResetForRespawn()
{
	Health = GetMaxHealth();
	TempHealth = 0.0f;
	DownedHealth = 0.0f;
	bBeingRevived = false;
	State = ELifeState::Alive;
	bDead = false;
}

void USurvivorHealthComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	if (State == ELifeState::Alive)
	{
		if (TempHealth > 0.0f)
			TempHealth = std::max(0.0f, TempHealth - GameTuning::TempHealthDecayPerSec * DeltaTime);
	}
	else if (State == ELifeState::Downed)
	{
		if (bBeingRevived) return;

		DownedHealth = std::max(0.0f, DownedHealth - GameTuning::DownedDecayPerSec * DeltaTime);
		if (DownedHealth <= 0.0f) Kill();
	}
}

void USurvivorHealthComponent::EnterDowned()
{
	State = ELifeState::Downed;
	Health = 0.0f;
	TempHealth = 0.0f;
	DownedHealth = GameTuning::DownedMaxHealth;
	bBeingRevived = false;

	if (OnDowned) OnDowned();
}

UStatComponent* USurvivorHealthComponent::GetStats() const
{
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return nullptr;

	for (UActorComponent* Component : OwnerActor->GetComponents())
	{
		if (UStatComponent* Stats = Cast<UStatComponent>(Component))
			return Stats;
	}
	return nullptr;
}
