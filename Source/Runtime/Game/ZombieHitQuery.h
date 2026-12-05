#pragma once

#include "Collision/Ray.h"
#include "Containers/Map.h"
#include "Game/ZombieDataStore.h"

struct FZombieTraceHit
{
	FZombieHandle Handle;
	FVector Position = FVector::ZeroVector;
	float Distance = 0.0f;
};

// Actor가 없는 좀비의 후보를 2m 격자로 좁힌 뒤 수직 캡슐과 광선을 검사한다.
class FZombieHitQuery
{
public:
	void Rebuild(const FZombieDataStore& Zombies);
	bool Trace(const FZombieDataStore& Zombies, const FRay& Ray, float MaxDistance,
		FZombieTraceHit& OutHit) const;

private:
	static constexpr float CellSize = 2.0f;
	static uint64 CellKey(int32 X, int32 Y);
	TMap<uint64, TArray<uint32>> Cells;
};
