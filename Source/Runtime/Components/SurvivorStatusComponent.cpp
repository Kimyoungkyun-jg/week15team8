#include "EnginePCH.h"
#include "Components/SurvivorStatusComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Components/CharacterMovementComponent.h"
#include <cmath>

USurvivorStatusComponent::USurvivorStatusComponent()
{
	InitializeHealth(5);
}

void USurvivorStatusComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->IsNetClient())
	{
		return;
	}

	ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner());
	if (!OwnerCharacter || IsDead())
	{
		return;
	}

	if (!CanMove())
	{
		if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
		{
			if (Movement->IsMovingOnGround() && !Movement->IsLaunchActive())
			{
				Movement->StopMovementImmediately();
			}
		}
	}
}

bool USurvivorStatusComponent::CanMove() const
{
	return !IsDead() &&
		!HasActionRestriction(EStatusActionRestriction::BlockMove) &&
		!IsGrabbed() &&
		!IsPinned();
}

bool USurvivorStatusComponent::CanJump() const
{
	return !IsDead() &&
		!HasActionRestriction(EStatusActionRestriction::BlockJump) &&
		!IsGrabbed() &&
		!IsPinned();
}

bool USurvivorStatusComponent::CanAttack() const
{
	return !IsDead() &&
		!HasActionRestriction(EStatusActionRestriction::BlockAttack) &&
		!IsGrabbed() &&
		!IsPinned();
}

bool USurvivorStatusComponent::IsGrabbed() const
{
	return HasEffect(EStatusEffectType::Grabbed);
}

bool USurvivorStatusComponent::IsPinned() const
{
	return HasEffect(EStatusEffectType::Pinned);
}

bool USurvivorStatusComponent::IsControlLocked() const
{
	return HasActionRestriction(EStatusActionRestriction::BlockMove) ||
		HasActionRestriction(EStatusActionRestriction::BlockJump) ||
		HasActionRestriction(EStatusActionRestriction::BlockAttack) ||
		IsGrabbed() ||
		IsPinned();
}

void USurvivorStatusComponent::ApplyControlLock(uint32 SourceId)
{
	if (SourceId == 0)
	{
		return;
	}

	FStatusEffectData Effect;
	Effect.Type = EStatusEffectType::ControlLock;
	Effect.SourceActorId = SourceId;
	Effect.Restrictions = EStatusActionRestriction::BlockAllSurvivorActions;
	ApplyEffect(Effect);
}

void USurvivorStatusComponent::ReleaseControlLock(uint32 SourceId)
{
	if (SourceId == 0)
	{
		return;
	}

	RemoveEffect(EStatusEffectType::ControlLock, SourceId);
}

void USurvivorStatusComponent::ApplyGrabEffect(uint32 SourceId, AActor* Instigator)
{
	if (SourceId == 0)
	{
		return;
	}

	FStatusEffectData Effect;
	Effect.Type = EStatusEffectType::Grabbed;
	Effect.SourceActorId = SourceId;
	Effect.Restrictions = EStatusActionRestriction::BlockAllSurvivorActions;
	Effect.Instigator = Instigator;
	ApplyEffect(Effect);
}

void USurvivorStatusComponent::ApplyPinEffect(uint32 SourceId, AActor* Instigator)
{
	if (SourceId == 0)
	{
		return;
	}

	FStatusEffectData Effect;
	Effect.Type = EStatusEffectType::Pinned;
	Effect.SourceActorId = SourceId;
	Effect.Restrictions = EStatusActionRestriction::BlockAllSurvivorActions;
	Effect.Instigator = Instigator;
	ApplyEffect(Effect);
}

void USurvivorStatusComponent::ApplyDamageOverTime(uint32 SourceId, int32 DamagePerTick, float TickInterval, float Duration, AActor* Instigator)
{
	if (SourceId == 0 || DamagePerTick <= 0 || !std::isfinite(TickInterval) || TickInterval <= 0.01f)
	{
		return;
	}

	// 같은 출처의 기존 지속 피해는 갱신해 중복 누적을 막는다
	FStatusEffectData Effect;
	Effect.Type = EStatusEffectType::DamageOverTime;
	Effect.SourceActorId = SourceId;
	Effect.Duration = (Duration > 0.0f) ? Duration : 0.0f;
	Effect.RemainingTime = Effect.Duration;
	Effect.DamagePerTick = DamagePerTick;
	Effect.TickInterval = TickInterval;
	Effect.Instigator = Instigator;
	ApplyEffect(Effect);
}

void USurvivorStatusComponent::ClearEffectsFrom(uint32 SourceId)
{
	RemoveEffectsFromSource(SourceId);
}

void USurvivorStatusComponent::HandleEffectsChanged()
{
	SyncOwnerLockState();
}

void USurvivorStatusComponent::SyncOwnerLockState()
{
	if (ACharacter* OwnerCharacter = Cast<ACharacter>(GetOwner()))
	{
		const bool bLocked = IsControlLocked();
		if (HasServerAuthority())
		{
			OwnerCharacter->SetControlLocked(bLocked);
		}
		if (bLocked && HasServerAuthority())
		{
			if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
			{
				Movement->StopMovementImmediately();
			}
		}
	}
}
