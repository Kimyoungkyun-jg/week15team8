#include "EnginePCH.h"
#include "Components/ZombieStatusComponent.h"
#include <cmath>

UZombieStatusComponent::UZombieStatusComponent()
{
	InitializeHealth(10);
}

bool UZombieStatusComponent::CanChase() const
{
	return !IsDead() &&
		!HasActionRestriction(EStatusActionRestriction::BlockChase) &&
		!HasEffect(EStatusEffectType::Stagger);
}

bool UZombieStatusComponent::CanUseAbility() const
{
	return !IsDead() &&
		!HasActionRestriction(EStatusActionRestriction::BlockAbility) &&
		!HasEffect(EStatusEffectType::Stagger);
}

void UZombieStatusComponent::ApplyStagger(uint32 SourceActorId, float Duration, AActor* Instigator)
{
	if (SourceActorId == 0 || !std::isfinite(Duration) || Duration <= 0.0f)
	{
		return;
	}

	FStatusEffectData Effect;
	Effect.Type = EStatusEffectType::Stagger;
	Effect.SourceActorId = SourceActorId;
	Effect.Duration = Duration;
	Effect.RemainingTime = Duration;
	Effect.Restrictions = EStatusActionRestriction::BlockAllZombieActions;
	Effect.Instigator = Instigator;
	ApplyEffect(Effect);
}

float UZombieStatusComponent::GetDamageMultiplier() const
{
	float Multiplier = 1.0f;
	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		const float EntryMul = ActiveEffects[Index].DamageMultiplier;
		if (std::isfinite(EntryMul) && EntryMul >= 0.0f)
		{
			Multiplier *= EntryMul;
		}
	}
	return FMath::Max(0.0f, Multiplier);
}

float UZombieStatusComponent::GetIncomingDamageMultiplier() const
{
	return GetDamageMultiplier();
}
