#pragma once

#include "Containers/Array.h"
#include "Game/ZombieDataStore.h"
#include "Game/ZombieSplineSystem.h"
#include "Game/ZombieHitQuery.h"
#include "Game/ZombieCrowdMovement.h"
#include <array>
#include <functional>

class AZombieSpawnPoint;
class AZombieWaveWaypoint;
class AZombieWaveTrigger;
class AZombieActor;
class FNavigationSystem;
class FLineBatcher;

// 서버에서 웨이브별 생성 예산을 관리한다. 실제 좀비 표현은 Spawn 콜백이 결정한다.
// 현재 웨이브는 경량 데이터로 생성하고 LOD 전환 시에만 Actor를 획득한다.
class FZombieWaveManager
{
public:
	bool StartWave(AZombieWaveTrigger& Trigger, const TArray<AZombieSpawnPoint*>& Points,
		const TArray<AZombieWaveWaypoint*>& Waypoints,
		const FVector& Goal, const FNavigationSystem& Navigation);
	bool SpawnAmbientZombie(const FVector& Position, float YawDegrees);
	void Tick(float DeltaTime,
		const std::function<AZombieActor*(int32, const FVector&, const FVector&)>& SpawnSpecial);
	void UpdateGoals(const TArray<FVector>& Players, const FNavigationSystem& Navigation, float DeltaTime);
	const FZombieDataStore& GetZombieData() const { return Zombies; }
	int32 GetPendingSpecialCount() const;
	FZombieDataStore& GetZombieData() { return Zombies; }
	const FZombieHitQuery& GetHitQuery() const { return HitQuery; }
	const FZombieSplineSystem& GetSplines() const { return Splines; }
	void RefreshHitQuery() { HitQuery.Rebuild(Zombies); }
	void DrawDebug(FLineBatcher& Lines) const;

private:
	struct FActiveWave
	{
		AZombieWaveTrigger* Trigger = nullptr;
		TArray<AZombieSpawnPoint*> Points;
		TArray<uint32> PathIds;
		TArray<TArray<FVector>> Routes;
		TArray<FZombieHandle> LastSpawned;
		TArray<FVector> DropStarts;
		TArray<float> DropSpawnCooldowns;
		std::array<int32, 6> SpecialRemaining{};
		uint32 Id = 0;
		int32 Spawned = 0;
		int32 SpecialSpawned = 0;
		uint32 NextPoint = 0;
		uint32 NextSpecialType = 0;
		float SpawnCredit = 0.0f;
		float SpecialSpawnCooldown = 0.0f;
		float RepathTime = 0.0f;
		FVector Goal = FVector::ZeroVector;
	};
	TArray<FActiveWave> Waves;
	TArray<FVector> LastPlayers;
	uint32 NextWaveId = 1;
	float PathFailureLogCooldown = 0.0f;
	FZombieDataStore Zombies;
	FZombieSplineSystem Splines;
	FZombieHitQuery HitQuery;
	FZombieCrowdMovement CrowdMovement;
};
