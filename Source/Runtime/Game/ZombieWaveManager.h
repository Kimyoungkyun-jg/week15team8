#pragma once

#include "Containers/Array.h"
#include "Game/ZombieDataStore.h"
#include "Game/ZombieSplineSystem.h"
#include "Game/ZombieHitQuery.h"
#include <functional>

class AZombieSpawnPoint;
class AZombieWaveTrigger;
class AZombieActor;

// 서버에서 웨이브별 생성 예산을 관리한다. 실제 좀비 표현은 Spawn 콜백이 결정한다.
class FZombieWaveManager
{
public:
	bool StartWave(AZombieWaveTrigger& Trigger, const TArray<AZombieSpawnPoint*>& Points);
	void Tick(float DeltaTime, const std::function<AZombieActor*(AZombieSpawnPoint&)>& Spawn);
	const FZombieDataStore& GetZombieData() const { return Zombies; }
	const FZombieHitQuery& GetHitQuery() const { return HitQuery; }

private:
	struct FActiveWave
	{
		AZombieWaveTrigger* Trigger = nullptr;
		TArray<AZombieSpawnPoint*> Points;
		int32 Spawned = 0;
		uint32 NextPoint = 0;
		float SpawnCredit = 0.0f;
	};
	TArray<FActiveWave> Waves;
	FZombieDataStore Zombies;
	FZombieSplineSystem Splines;
	FZombieHitQuery HitQuery;
};
