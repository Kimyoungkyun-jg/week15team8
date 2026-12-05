#include "EnginePCH.h"
#include "Game/ZombieSplineSystem.h"
#include "Navigation/NavigationSystem.h"
#include "Game/ZombieDataStore.h"
#include <algorithm>
#include <cmath>
#include <utility>

uint32 FZombieSplineSystem::AddPath(const TArray<FVector>& Corners)
{
	if (Corners.Num() < 2) return 0;
	FPath Path;
	Path.Corners.Add(Corners[0]);
	Path.CumulativeDistance.Add(0.0f);
	for (int32 Index = 1; Index < Corners.Num(); ++Index)
	{
		const FVector Segment = Corners[Index] - Path.Corners.Last();
		const float Length = Segment.Length();
		if (!std::isfinite(Length)) return 0;
		if (Length <= 0.001f) continue;
		const float TotalLength = Path.CumulativeDistance.Last() + Length;
		if (!std::isfinite(TotalLength)) return 0;
		Path.Corners.Add(Corners[Index]);
		Path.CumulativeDistance.Add(TotalLength);
	}
	if (Path.Corners.Num() < 2) return 0;
	Paths.Add(std::move(Path));
	return static_cast<uint32>(Paths.Num());
}

uint32 FZombieSplineSystem::AddNavPath(const FNavigationSystem& Navigation, const FVector& Start, const FVector& Goal)
{
	FPathFindingQuery Query;
	Query.Start = Start;
	Query.Goal = Goal;
	Query.Selection.bRequiresAgent = true;
	Query.Selection.Agent = FNavAgentProperties{};
	const FPathFindingResult Result = Navigation.FindPath(Query);
	if (Result.Status != ENavPathStatus::Success || !Result.ProjectedStart || !Result.ProjectedGoal)
		return 0;
	TArray<FVector> Corners;
	Corners.Add(*Result.ProjectedStart);
	for (const FVector& Corner : Result.Corners) Corners.Add(Corner);
	Corners.Add(*Result.ProjectedGoal);
	return AddPath(Corners);
}

bool FZombieSplineSystem::Evaluate(uint32 PathId, float Distance, FVector& OutPosition, FVector& OutDirection) const
{
	if (PathId == 0 || PathId > static_cast<uint32>(Paths.Num()) || !std::isfinite(Distance)) return false;
	const FPath& Path = Paths[PathId - 1];
	const float Clamped = std::clamp(Distance, 0.0f, Path.CumulativeDistance.Last());
	int32 Segment = 1;
	while (Segment + 1 < Path.CumulativeDistance.Num() && Path.CumulativeDistance[Segment] < Clamped)
		++Segment;
	const float Start = Path.CumulativeDistance[Segment - 1];
	const float Length = Path.CumulativeDistance[Segment] - Start;
	OutDirection = (Path.Corners[Segment] - Path.Corners[Segment - 1]) / Length;
	OutPosition = Path.Corners[Segment - 1] + OutDirection * (Clamped - Start);
	return true;
}

float FZombieSplineSystem::GetLength(uint32 PathId) const
{
	return PathId > 0 && PathId <= static_cast<uint32>(Paths.Num())
		? Paths[PathId - 1].CumulativeDistance.Last() : 0.0f;
}

void FZombieSplineSystem::Advance(FZombieDataStore& Zombies, float DeltaTime) const
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) return;
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || Snapshot.LOD != EZombieLOD::Spline || Snapshot.PathId == 0) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		const float NextDistance = std::min(GetLength(Zombie->PathId),
			Zombie->DistanceAlongPath + Zombie->MoveSpeed * DeltaTime);
		FVector Direction;
		if (!Evaluate(Zombie->PathId, NextDistance, Zombie->Position, Direction)) continue;
		Zombie->Velocity = NextDistance < GetLength(Zombie->PathId)
			? Direction * Zombie->MoveSpeed : FVector::ZeroVector;
		Zombie->DistanceAlongPath = NextDistance;
	}
}
