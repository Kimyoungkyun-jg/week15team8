#pragma once

#include "Containers/Array.h"
#include "Game/ZombieDataStore.h"
#include <functional>

class AZombieActor;
class FZombieSplineSystem;

// 거리 이력과 전투 슬롯을 적용해 경량 데이터와 전투 Actor를 전환한다.
class FZombieLODManager
{
public:
	void Tick(float DeltaTime, FZombieDataStore& Zombies, const FZombieSplineSystem& Splines,
		const TArray<FVector>& Players,
		int32 MaxCombat, const std::function<AZombieActor*(const FZombieData&)>& Acquire);

private:
	float EvaluationTime = 0.0f;
};
