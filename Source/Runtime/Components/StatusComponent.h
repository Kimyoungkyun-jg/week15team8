#pragma once

#include "Components/ActorComponent.h"
#include "Containers/Array.h"
#include "Network/LanProtocol.h"
#include <functional>
#include "StatusComponent.generated.h"

class AActor;

enum class EStatusEffectType : uint8
{
	None = 0,
	ControlLock = 1,
	Grabbed = 2,
	Pinned = 3,
	DamageOverTime = 4,
	Stagger = 5,
	Slow = 6,
	Vulnerability = 7,
};

enum class EStatusActionRestriction : uint8
{
	None = 0,
	BlockMove = 1 << 0,
	BlockJump = 1 << 1,
	BlockAttack = 1 << 2,
	BlockChase = 1 << 3,
	BlockAbility = 1 << 4,
	BlockAllSurvivorActions = BlockMove | BlockJump | BlockAttack,
	BlockAllZombieActions = BlockChase | BlockAbility,
};
DEFINE_ENUM_OPERATORS(EStatusActionRestriction)

// 상태 효과 공용 데이터
struct FStatusEffectData
{
	EStatusEffectType Type = EStatusEffectType::None;
	uint32 SourceActorId = 0;
	float Duration = 0.0f;
	float RemainingTime = 0.0f;
	int32 DamagePerTick = 0;
	float TickInterval = 0.0f;
	float ElapsedSinceTick = 0.0f;
	float DamageMultiplier = 1.0f;
	EStatusActionRestriction Restrictions = EStatusActionRestriction::None;
	AActor* Instigator = nullptr;
};

// 체력과 상태 효과를 서버 권한으로 계산하고 복제하는 공통 컴포넌트
UCLASS()
class UStatusComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	using FOnStatusDamaged = std::function<void(int32 DamageAmount, int32 NewHealth, AActor* Instigator)>;
	using FOnStatusDied = std::function<void(AActor* Killer)>;
	using FOnStatusHealthChanged = std::function<void(int32 OldHealth, int32 NewHealth)>;
	using FOnStatusEffectsChanged = std::function<void()>;

	UStatusComponent();

	void TickComponent(float DeltaTime) override;
	void EndPlay() override;
	void PostEditChangeProperty(const FProperty& Property) override;

	void InitializeHealth(int32 InMaxHealth);
	int32 ApplyDamage(int32 DamageAmount, AActor* DamageInstigator = nullptr);
	int32 Heal(int32 HealAmount);
	bool SetHealth(int32 InHealth);
	bool IsDead() const { return CurrentHealth <= 0; }
	int32 GetHealth() const { return CurrentHealth; }
	int32 GetMaxHealth() const { return MaxHealth; }

	void ApplyEffect(const FStatusEffectData& Effect);
	bool RemoveEffect(EStatusEffectType EffectType, uint32 SourceActorId = 0);
	int32 RemoveEffectsFromSource(uint32 SourceActorId);
	void ClearAllEffects();
	void TickEffects(float DeltaTime);

	bool HasEffect(EStatusEffectType EffectType) const;
	bool HasEffectFromSource(EStatusEffectType EffectType, uint32 SourceActorId) const;
	bool HasActionRestriction(EStatusActionRestriction Restriction) const;
	const TArray<FStatusEffectData>& GetActiveEffects() const { return ActiveEffects; }

	void BuildReplicatedEffects(TArray<FLanStatusEffectEntry>& OutEntries) const;
	void ApplyReplicatedStatusEffectUpdate(const FLanComponentStatusEffectUpdate& Update);

	UFUNCTION()
	void OnRep_CurrentHealth();

	FOnStatusDamaged OnDamaged;
	FOnStatusDied OnDied;
	FOnStatusHealthChanged OnHealthChanged;
	FOnStatusEffectsChanged OnEffectsChanged;

protected:
	void OnRegister() override;
	bool HasServerAuthority() const;
	virtual float GetIncomingDamageMultiplier() const { return 1.0f; }
	virtual void HandleEffectsChanged() {}

	UPROPERTY(EditAnywhere)
	int32 MaxHealth = 10;

	UPROPERTY(ReplicatedUsing=OnRep_CurrentHealth)
	int32 CurrentHealth = 10;

	TArray<FStatusEffectData> ActiveEffects;

private:
	void NotifyEffectsChanged();
	static FStatusEffectData FromReplicatedEntry(const FLanStatusEffectEntry& Entry);
	static FLanStatusEffectEntry ToReplicatedEntry(const FStatusEffectData& Data);

	int32 LastObservedHealth = 10;
	bool bDiedDispatched = false;
};
