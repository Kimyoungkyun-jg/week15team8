#include "EnginePCH.h"
#include "Components/StatusComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include <cmath>

UStatusComponent::UStatusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicated(true);
}

void UStatusComponent::OnRegister()
{
	Super::OnRegister();
	LastObservedHealth = CurrentHealth;
	bDiedDispatched = (CurrentHealth <= 0);
}

void UStatusComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
	TickEffects(DeltaTime);
}

void UStatusComponent::EndPlay()
{
	ClearAllEffects();
	Super::EndPlay();
}

void UStatusComponent::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);
	if (Property.Name == "MaxHealth")
	{
		MaxHealth = FMath::Max(1, MaxHealth);
		CurrentHealth = MaxHealth;
		LastObservedHealth = CurrentHealth;
		bDiedDispatched = false;
	}
}

bool UStatusComponent::HasServerAuthority() const
{
	UWorld* World = GetWorld();
	return !World || !World->IsNetClient();
}

void UStatusComponent::InitializeHealth(int32 InMaxHealth)
{
	const int32 SafeMax = FMath::Max(1, InMaxHealth);
	MaxHealth = SafeMax;
	CurrentHealth = SafeMax;
	LastObservedHealth = SafeMax;
	bDiedDispatched = false;
}

int32 UStatusComponent::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	if (!HasServerAuthority() || DamageAmount <= 0 || IsDead())
	{
		return 0;
	}

	const float Multiplier = FMath::Max(0.0f, GetIncomingDamageMultiplier());
	const int32 ScaledDamage = static_cast<int32>(std::lround(static_cast<float>(DamageAmount) * Multiplier));
	if (ScaledDamage <= 0)
	{
		return 0;
	}

	const int32 OldHealth = CurrentHealth;
	CurrentHealth = FMath::Max(0, CurrentHealth - ScaledDamage);
	LastObservedHealth = CurrentHealth;
	const int32 AppliedDamage = OldHealth - CurrentHealth;

	if (OnHealthChanged && CurrentHealth != OldHealth)
	{
		OnHealthChanged(OldHealth, CurrentHealth);
	}
	if (OnDamaged && AppliedDamage > 0)
	{
		OnDamaged(AppliedDamage, CurrentHealth, DamageInstigator);
	}
	if (CurrentHealth <= 0 && !bDiedDispatched)
	{
		bDiedDispatched = true;
		ClearAllEffects();
		if (OnDied)
		{
			OnDied(DamageInstigator);
		}
	}
	return AppliedDamage;
}

int32 UStatusComponent::Heal(int32 HealAmount)
{
	if (!HasServerAuthority() || HealAmount <= 0 || IsDead())
	{
		return 0;
	}

	const int32 OldHealth = CurrentHealth;
	CurrentHealth = FMath::Min(MaxHealth, CurrentHealth + HealAmount);
	LastObservedHealth = CurrentHealth;
	const int32 Healed = CurrentHealth - OldHealth;

	if (OnHealthChanged && Healed > 0)
	{
		OnHealthChanged(OldHealth, CurrentHealth);
	}
	return Healed;
}

bool UStatusComponent::SetHealth(int32 InHealth)
{
	if (!HasServerAuthority() || InHealth <= 0 || IsDead())
	{
		return false;
	}

	const int32 OldHealth = CurrentHealth;
	if (InHealth > MaxHealth)
	{
		MaxHealth = InHealth;
	}
	CurrentHealth = InHealth;
	LastObservedHealth = CurrentHealth;

	if (OnHealthChanged && CurrentHealth != OldHealth)
	{
		OnHealthChanged(OldHealth, CurrentHealth);
	}
	return true;
}

void UStatusComponent::ApplyEffect(const FStatusEffectData& Effect)
{
	if (!HasServerAuthority() || Effect.Type == EStatusEffectType::None || IsDead())
	{
		return;
	}

	FStatusEffectData Normalized;
	Normalized.Type = Effect.Type;
	Normalized.SourceActorId = Effect.SourceActorId;
	Normalized.Duration = (std::isfinite(Effect.Duration) && Effect.Duration > 0.0f) ? Effect.Duration : 0.0f;
	if (Normalized.Duration > 0.0f)
	{
		const bool bHasValidRemaining = std::isfinite(Effect.RemainingTime) && Effect.RemainingTime > 0.0f;
		Normalized.RemainingTime = bHasValidRemaining ? FMath::Min(Effect.RemainingTime, Normalized.Duration) : Normalized.Duration;
	}
	else
	{
		Normalized.RemainingTime = 0.0f;
	}
	Normalized.DamagePerTick = FMath::Max(0, Effect.DamagePerTick);
	Normalized.TickInterval = (std::isfinite(Effect.TickInterval) && Effect.TickInterval > 0.01f) ? Effect.TickInterval : 0.0f;
	Normalized.ElapsedSinceTick = 0.0f;
	Normalized.DamageMultiplier = (std::isfinite(Effect.DamageMultiplier) && Effect.DamageMultiplier >= 0.0f) ? Effect.DamageMultiplier : 1.0f;
	Normalized.Restrictions = Effect.Restrictions;
	Normalized.Instigator = Effect.Instigator;

	// 동일 종류와 원인 효과는 중복 추가 대신 갱신한다
	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		FStatusEffectData& Existing = ActiveEffects[Index];
		if (Existing.Type == Normalized.Type && Existing.SourceActorId == Normalized.SourceActorId)
		{
			const float PreservedElapsed = Existing.ElapsedSinceTick;
			Existing = Normalized;
			Existing.ElapsedSinceTick = (Existing.TickInterval > 0.0f)
				? FMath::Min(PreservedElapsed, Existing.TickInterval)
				: 0.0f;
			NotifyEffectsChanged();
			return;
		}
	}

	ActiveEffects.Add(Normalized);
	NotifyEffectsChanged();
}

bool UStatusComponent::RemoveEffect(EStatusEffectType EffectType, uint32 SourceActorId)
{
	if (!HasServerAuthority() || EffectType == EStatusEffectType::None)
	{
		return false;
	}

	bool bRemoved = false;
	for (int32 Index = ActiveEffects.Num() - 1; Index >= 0; --Index)
	{
		const FStatusEffectData& Entry = ActiveEffects[Index];
		if (Entry.Type == EffectType && (SourceActorId == 0 || Entry.SourceActorId == SourceActorId))
		{
			ActiveEffects.RemoveAt(static_cast<uint32>(Index));
			bRemoved = true;
		}
	}

	if (bRemoved)
	{
		NotifyEffectsChanged();
	}
	return bRemoved;
}

int32 UStatusComponent::RemoveEffectsFromSource(uint32 SourceActorId)
{
	if (!HasServerAuthority() || SourceActorId == 0)
	{
		return 0;
	}

	int32 RemovedCount = 0;
	for (int32 Index = ActiveEffects.Num() - 1; Index >= 0; --Index)
	{
		if (ActiveEffects[Index].SourceActorId == SourceActorId)
		{
			ActiveEffects.RemoveAt(static_cast<uint32>(Index));
			++RemovedCount;
		}
	}

	if (RemovedCount > 0)
	{
		NotifyEffectsChanged();
	}
	return RemovedCount;
}

void UStatusComponent::ClearAllEffects()
{
	if (ActiveEffects.IsEmpty())
	{
		return;
	}

	ActiveEffects.Reset();
	NotifyEffectsChanged();
}

void UStatusComponent::TickEffects(float DeltaTime)
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->IsNetClient())
	{
		return;
	}

	if (IsDead())
	{
		ClearAllEffects();
		return;
	}

	struct FPendingPeriodicDamage
	{
		int32 Amount = 0;
		AActor* Instigator = nullptr;
	};

	TArray<FPendingPeriodicDamage> PendingDamages;
	bool bExpiredAny = false;

	for (int32 Index = ActiveEffects.Num() - 1; Index >= 0; --Index)
	{
		FStatusEffectData& Entry = ActiveEffects[Index];
		if (Entry.Duration > 0.0f)
		{
			Entry.RemainingTime -= DeltaTime;
		}

		if (Entry.DamagePerTick > 0 && Entry.TickInterval > 0.01f)
		{
			Entry.ElapsedSinceTick += DeltaTime;
			while (Entry.ElapsedSinceTick >= Entry.TickInterval)
			{
				Entry.ElapsedSinceTick -= Entry.TickInterval;
				AActor* ValidInstigator = (Entry.Instigator && !World->IsPendingDestroy(Entry.Instigator)) ? Entry.Instigator : nullptr;
				FPendingPeriodicDamage TickDamage;
				TickDamage.Amount = Entry.DamagePerTick;
				TickDamage.Instigator = ValidInstigator;
				PendingDamages.Add(TickDamage);
			}
		}

		if (Entry.Duration > 0.0f && Entry.RemainingTime <= 0.0f)
		{
			ActiveEffects.RemoveAt(static_cast<uint32>(Index));
			bExpiredAny = true;
		}
	}

	if (bExpiredAny)
	{
		NotifyEffectsChanged();
	}

	for (int32 Index = 0; Index < PendingDamages.Num(); ++Index)
	{
		ApplyDamage(PendingDamages[Index].Amount, PendingDamages[Index].Instigator);
		if (IsDead())
		{
			return;
		}
	}
}

bool UStatusComponent::HasEffect(EStatusEffectType EffectType) const
{
	if (EffectType == EStatusEffectType::None)
	{
		return false;
	}

	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		if (ActiveEffects[Index].Type == EffectType)
		{
			return true;
		}
	}
	return false;
}

bool UStatusComponent::HasEffectFromSource(EStatusEffectType EffectType, uint32 SourceActorId) const
{
	if (EffectType == EStatusEffectType::None)
	{
		return false;
	}

	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		const FStatusEffectData& Entry = ActiveEffects[Index];
		if (Entry.Type == EffectType && Entry.SourceActorId == SourceActorId)
		{
			return true;
		}
	}
	return false;
}

bool UStatusComponent::HasActionRestriction(EStatusActionRestriction Restriction) const
{
	if (Restriction == EStatusActionRestriction::None)
	{
		return false;
	}

	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		if ((ActiveEffects[Index].Restrictions & Restriction) != EStatusActionRestriction::None)
		{
			return true;
		}
	}
	return false;
}

FStatusEffectData UStatusComponent::FromReplicatedEntry(const FLanStatusEffectEntry& Entry)
{
	FStatusEffectData Data;
	Data.Type = static_cast<EStatusEffectType>(Entry.EffectType);
	Data.SourceActorId = Entry.SourceActorId;
	Data.Duration = Entry.Duration;
	Data.RemainingTime = Entry.RemainingTime;
	Data.DamagePerTick = Entry.DamagePerTick;
	Data.TickInterval = Entry.TickInterval;
	Data.ElapsedSinceTick = 0.0f;
	Data.DamageMultiplier = Entry.DamageMultiplier;
	Data.Restrictions = static_cast<EStatusActionRestriction>(Entry.Restrictions);
	Data.Instigator = nullptr;
	return Data;
}

FLanStatusEffectEntry UStatusComponent::ToReplicatedEntry(const FStatusEffectData& Data)
{
	FLanStatusEffectEntry Entry;
	Entry.EffectType = static_cast<uint8>(Data.Type);
	Entry.SourceActorId = Data.SourceActorId;
	Entry.Duration = Data.Duration;
	Entry.RemainingTime = Data.RemainingTime;
	Entry.DamagePerTick = Data.DamagePerTick;
	Entry.TickInterval = Data.TickInterval;
	Entry.DamageMultiplier = Data.DamageMultiplier;
	Entry.Restrictions = static_cast<uint8>(Data.Restrictions);
	return Entry;
}

void UStatusComponent::BuildReplicatedEffects(TArray<FLanStatusEffectEntry>& OutEntries) const
{
	OutEntries.Reset();
	OutEntries.Reserve(ActiveEffects.Num());
	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		OutEntries.Add(ToReplicatedEntry(ActiveEffects[Index]));
	}
}

void UStatusComponent::ApplyReplicatedStatusEffectUpdate(const FLanComponentStatusEffectUpdate& Update)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsNetClient())
	{
		return;
	}

	switch (Update.Operation)
	{
	case ELanStatusEffectUpdateOp::FullSnapshot:
	{
		ActiveEffects.Reset();
		ActiveEffects.Reserve(Update.Entries.Num());
		for (int32 Index = 0; Index < Update.Entries.Num(); ++Index)
		{
			const FStatusEffectData Incoming = FromReplicatedEntry(Update.Entries[Index]);
			if (Incoming.Type != EStatusEffectType::None)
			{
				ActiveEffects.Add(Incoming);
			}
		}
		break;
	}
	case ELanStatusEffectUpdateOp::AddOrUpdate:
	{
		for (int32 EntryIdx = 0; EntryIdx < Update.Entries.Num(); ++EntryIdx)
		{
			const FStatusEffectData Incoming = FromReplicatedEntry(Update.Entries[EntryIdx]);
			if (Incoming.Type == EStatusEffectType::None)
			{
				continue;
			}
			bool bUpdated = false;
			for (int32 ActiveIdx = 0; ActiveIdx < ActiveEffects.Num(); ++ActiveIdx)
			{
				if (ActiveEffects[ActiveIdx].Type == Incoming.Type &&
					ActiveEffects[ActiveIdx].SourceActorId == Incoming.SourceActorId)
				{
					ActiveEffects[ActiveIdx] = Incoming;
					bUpdated = true;
					break;
				}
			}
			if (!bUpdated)
			{
				ActiveEffects.Add(Incoming);
			}
		}
		break;
	}
	case ELanStatusEffectUpdateOp::Remove:
	{
		for (int32 EntryIdx = 0; EntryIdx < Update.Entries.Num(); ++EntryIdx)
		{
			const EStatusEffectType TargetType = static_cast<EStatusEffectType>(Update.Entries[EntryIdx].EffectType);
			const uint32 TargetSource = Update.Entries[EntryIdx].SourceActorId;
			for (int32 ActiveIdx = ActiveEffects.Num() - 1; ActiveIdx >= 0; --ActiveIdx)
			{
				if (ActiveEffects[ActiveIdx].Type == TargetType &&
					ActiveEffects[ActiveIdx].SourceActorId == TargetSource)
				{
					ActiveEffects.RemoveAt(static_cast<uint32>(ActiveIdx));
				}
			}
		}
		break;
	}
	case ELanStatusEffectUpdateOp::ClearAll:
	{
		ActiveEffects.Reset();
		break;
	}
	default:
		return;
	}

	NotifyEffectsChanged();
}

void UStatusComponent::OnRep_CurrentHealth()
{
	const int32 OldHealth = LastObservedHealth;
	LastObservedHealth = CurrentHealth;
	if (CurrentHealth > 0) bDiedDispatched = false;

	if (OnHealthChanged && CurrentHealth != OldHealth)
	{
		OnHealthChanged(OldHealth, CurrentHealth);
	}
	if (CurrentHealth < OldHealth && OnDamaged)
	{
		OnDamaged(OldHealth - CurrentHealth, CurrentHealth, nullptr);
	}
	if (CurrentHealth <= 0 && !bDiedDispatched)
	{
		bDiedDispatched = true;
		if (OnDied)
		{
			OnDied(nullptr);
		}
	}
}

void UStatusComponent::NotifyEffectsChanged()
{
	HandleEffectsChanged();
	if (OnEffectsChanged)
	{
		OnEffectsChanged();
	}
}
