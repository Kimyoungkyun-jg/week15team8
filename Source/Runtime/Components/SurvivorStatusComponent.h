#pragma once

#include "Components/StatusComponent.h"
#include "SurvivorStatusComponent.generated.h"

class AActor;

// 생존자의 제어 잠금과 지속 피해 효과를 소스 단위로 관리한다
UCLASS()
class USurvivorStatusComponent : public UStatusComponent
{
	GENERATED_BODY()
public:
	USurvivorStatusComponent();

	void TickComponent(float DeltaTime) override;

	bool CanMove() const;
	bool CanJump() const;
	bool CanAttack() const;
	bool IsGrabbed() const;
	bool IsPinned() const;

	void ApplyControlLock(uint32 SourceId);
	void ReleaseControlLock(uint32 SourceId);
	void ApplyGrabEffect(uint32 SourceId, AActor* Instigator = nullptr);
	void ApplyPinEffect(uint32 SourceId, AActor* Instigator = nullptr);
	bool IsControlLocked() const;

	void ApplyDamageOverTime(uint32 SourceId, int32 DamagePerTick, float TickInterval, float Duration, AActor* Instigator);
	void ClearEffectsFrom(uint32 SourceId);

protected:
	void HandleEffectsChanged() override;

private:
	void SyncOwnerLockState();
};
