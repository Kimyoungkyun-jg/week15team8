#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include <functional>
#include "HealthComponent.generated.h"

// 체력과 피해 처리. 좀비도 이 컴포넌트를 그대로 쓴다.
// 생존자는 USurvivorHealthComponent(임시 체력, 빈사)를 쓴다.
UCLASS()
class UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 기본 동작: Health -= Amount, 0이 되면 사망.
	virtual void ApplyDamage(const FDamageInfo& Info);
	virtual float GetMaxHealth() const { return MaxHealth; }

	float GetHealth() const { return Health; }
	// 최대 체력을 바꾸고 가득 채운다 (좀비 Lua 튜닝용)
	void SetMaxHealthAndFill(float InMax) { MaxHealth = InMax; Health = GetMaxHealth(); bDead = false; }
	virtual bool IsDead() const { return bDead; }

	std::function<void(const FDamageInfo&)> OnDamaged;
	std::function<void()> OnDied;

	UPROPERTY(EditAnywhere)
	float MaxHealth = 100.0f;

protected:
	virtual void BeginPlay() override;   // Health = GetMaxHealth()
	void Die();                          // bDead = true, OnDied 호출

	UPROPERTY(VisibleAnywhere)
	float Health = 100.0f;
	bool bDead = false;
};

// 액터에 붙은 UHealthComponent(또는 하위 클래스)를 찾는다. 없으면 nullptr.
// 엔진에 타입으로 컴포넌트를 찾는 함수가 없어서 GetComponents()를 돌며 Cast한다.
UHealthComponent* FindHealth(AActor* Actor);
