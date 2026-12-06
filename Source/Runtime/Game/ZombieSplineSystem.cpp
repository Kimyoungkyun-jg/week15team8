#include "EnginePCH.h"
#include "Game/ZombieSplineSystem.h"
#include "Navigation/NavigationSystem.h"
#include "Game/ZombieDataStore.h"
#include "Render/LineBatcher.h"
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
	return AddNavPathVia(Navigation, Start, {}, Goal);
}

uint32 FZombieSplineSystem::AddNavPathVia(const FNavigationSystem& Navigation, const FVector& Start,
	const TArray<FVector>& Waypoints, const FVector& Goal, int32* FailedSegment)
{
	if (FailedSegment) *FailedSegment = -1;
	// 경량 좀비 위치는 액터 캡슐 중심 기준이다. NavMesh의 발밑 좌표를 같은 기준으로 올린다.
	constexpr float CapsuleHalfHeight = 0.85f;
	const FVector CenterOffset(0.0f, 0.0f, CapsuleHalfHeight);
	TArray<FVector> Corners;
	FVector From = Start;
	for (int32 Index = 0; Index <= Waypoints.Num(); ++Index)
	{
		FPathFindingQuery Query;
		Query.Start = From;
		Query.Goal = Index < Waypoints.Num() ? Waypoints[Index] : Goal;
		Query.Selection.bRequiresAgent = true;
		Query.Selection.Agent = FNavAgentProperties{};
		const FPathFindingResult Result = Navigation.FindPath(Query);
		if (Result.Status != ENavPathStatus::Success || !Result.ProjectedStart || !Result.ProjectedGoal)
		{
			if (FailedSegment) *FailedSegment = Index;
			return 0;
		}
		if (Corners.IsEmpty()) Corners.Add(*Result.ProjectedStart + CenterOffset);
		for (const FVector& Corner : Result.Corners) Corners.Add(Corner + CenterOffset);
		Corners.Add(*Result.ProjectedGoal + CenterOffset);
		From = *Result.ProjectedGoal;
	}
	const uint32 PathId = AddPath(Corners);
	if (PathId != 0) Paths[PathId - 1].bManual = !Waypoints.IsEmpty();
	return PathId;
}

bool FZombieSplineSystem::ReplaceNavPath(uint32 PathId, const FNavigationSystem& Navigation,
	const FVector& Start, const FVector& Goal)
{
	return ReplaceNavPathVia(PathId, Navigation, Start, {}, Goal);
}

bool FZombieSplineSystem::ReplaceNavPathVia(uint32 PathId, const FNavigationSystem& Navigation,
	const FVector& Start, const TArray<FVector>& Waypoints, const FVector& Goal)
{
	if (PathId == 0 || PathId > static_cast<uint32>(Paths.Num())) return false;
	const uint32 NewId = AddNavPathVia(Navigation, Start, Waypoints, Goal);
	if (NewId == 0) return false;
	Paths[PathId - 1] = std::move(Paths.Last());
	Paths.Pop();
	return true;
}

void FZombieSplineSystem::DrawDebug(FLineBatcher& Lines) const
{
	for (const FPath& Path : Paths)
		Lines.AddPath(Path.Corners, Path.bManual
			? FVector4(1.0f, 0.65f, 0.15f, 1.0f) : FVector4(0.15f, 0.85f, 1.0f, 1.0f));
}

bool FZombieSplineSystem::Evaluate(uint32 PathId, float Distance, FVector& OutPosition, FVector& OutDirection) const
{
	if (PathId == 0 || PathId > static_cast<uint32>(Paths.Num()) || !std::isfinite(Distance)) return false;
	const FPath& Path = Paths[PathId - 1];
	const float Clamped = std::clamp(Distance, 0.0f, Path.CumulativeDistance.Last());
	const int32 Segment = static_cast<int32>(std::lower_bound(
		Path.CumulativeDistance.begin() + 1, Path.CumulativeDistance.end(), Clamped) -
		Path.CumulativeDistance.begin());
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

bool FZombieSplineSystem::FindClosestDistance(uint32 PathId, const FVector& Position,
	float MaxOffset, float& OutDistance) const
{
	if (PathId == 0 || PathId > static_cast<uint32>(Paths.Num()) || MaxOffset < 0.0f) return false;
	const FPath& Path = Paths[PathId - 1];
	float BestSquared = MaxOffset * MaxOffset;
	bool bFound = false;
	for (int32 Index = 1; Index < Path.Corners.Num(); ++Index)
	{
		const FVector Segment = Path.Corners[Index] - Path.Corners[Index - 1];
		const float LengthSquared = Segment.SizeSquared();
		if (LengthSquared <= 0.0f) continue;
		const float T = std::clamp((Position - Path.Corners[Index - 1]).Dot(Segment) / LengthSquared, 0.0f, 1.0f);
		const FVector Projected = Path.Corners[Index - 1] + Segment * T;
		const float DistanceSquared = (Position - Projected).SizeSquared();
		if (DistanceSquared > BestSquared) continue;
		BestSquared = DistanceSquared;
		OutDistance = Path.CumulativeDistance[Index - 1] +
			(Path.CumulativeDistance[Index] - Path.CumulativeDistance[Index - 1]) * T;
		bFound = true;
	}
	return bFound;
}

void FZombieSplineSystem::Advance(FZombieDataStore& Zombies, float DeltaTime) const
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) return;
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || Snapshot.LOD != EZombieLOD::Spline || Snapshot.PathId == 0 ||
			Snapshot.StunRemaining > 0.0f || Snapshot.bDropping) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		const float NextDistance = std::min(GetLength(Zombie->PathId),
			Zombie->DistanceAlongPath + Zombie->MoveSpeed * DeltaTime);
		FVector Direction;
		if (!Evaluate(Zombie->PathId, NextDistance, Zombie->Position, Direction)) continue;
		const FVector Right(-Direction.Y, Direction.X, 0.0f);
		Zombie->Position += Right.GetSafeNormal() * Zombie->LaneOffset;
		Zombie->Velocity = NextDistance < GetLength(Zombie->PathId)
			? Direction * Zombie->MoveSpeed : FVector::ZeroVector;
		const FVector PlanarDirection(Direction.X, Direction.Y, 0.0f);
		if (PlanarDirection.SizeSquared() > 0.0001f)
			Zombie->FacingDirection = PlanarDirection.GetSafeNormal();
		Zombie->DistanceAlongPath = NextDistance;
	}
}
