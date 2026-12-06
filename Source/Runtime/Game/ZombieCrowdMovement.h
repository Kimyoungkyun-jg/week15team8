#pragma once

#include "Game/ZombieDataStore.h"

class FZombieSplineSystem;

// 공유 경로를 따라 이동하며 근처 개체와 간격을 유지한다.
class FZombieCrowdMovement
{
public:
	void Tick(FZombieDataStore& Zombies, const FZombieSplineSystem& Splines,
		const TArray<FVector>& Players, float DeltaTime);
private:
	float SteeringTime = 0.0f;
};
