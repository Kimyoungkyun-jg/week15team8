#pragma once

#include "Components/StatusComponent.h"
#include "ZombieStatusComponent.generated.h"

class AActor;

// 좀비의 추적과 능력 허용 및 경직과 피해 배율을 관리한다
UCLASS()
class UZombieStatusComponent : public UStatusComponent
{
	GENERATED_BODY()
public:
	UZombieStatusComponent();

	bool CanChase() const;
	bool CanUseAbility() const;
	void ApplyStagger(uint32 SourceActorId, float Duration, AActor* Instigator = nullptr);
	float GetDamageMultiplier() const;

protected:
	float GetIncomingDamageMultiplier() const override;
};
