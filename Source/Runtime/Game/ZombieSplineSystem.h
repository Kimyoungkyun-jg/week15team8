#pragma once

#include "Containers/Array.h"
#include "Math/Vector.h"

class FNavigationSystem;
class FZombieDataStore;

// NavMesh에서 얻은 경로를 거리 기준으로 평가한다. PathId 0은 유효하지 않다.
class FZombieSplineSystem
{
public:
	uint32 AddPath(const TArray<FVector>& Corners);
	uint32 AddNavPath(const FNavigationSystem& Navigation, const FVector& Start, const FVector& Goal);
	bool ReplaceNavPath(uint32 PathId, const FNavigationSystem& Navigation, const FVector& Start, const FVector& Goal);
	bool Evaluate(uint32 PathId, float Distance, FVector& OutPosition, FVector& OutDirection) const;
	float GetLength(uint32 PathId) const;
	bool FindClosestDistance(uint32 PathId, const FVector& Position, float MaxOffset,
		float& OutDistance) const;
	void Advance(FZombieDataStore& Zombies, float DeltaTime) const;

private:
	struct FPath
	{
		TArray<FVector> Corners;
		TArray<float> CumulativeDistance;
	};
	TArray<FPath> Paths;
};
