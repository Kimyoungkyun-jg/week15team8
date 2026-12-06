#include "EnginePCH.h"
#include "Game/ZombieCrowdMovement.h"
#include "Game/ZombieSplineSystem.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>

namespace
{
	uint64 CellKey(int32 X, int32 Y)
	{
		return (static_cast<uint64>(static_cast<uint32>(X)) << 32) | static_cast<uint32>(Y);
	}
}

void FZombieCrowdMovement::Tick(FZombieDataStore& Zombies, const FZombieSplineSystem& Splines, float DeltaTime)
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) return;
	const TArray<FZombieData>& All = Zombies.GetAll();
	SteeringTime += DeltaTime;
	if (SteeringTime < 1.0f / 15.0f)
	{
		for (const FZombieData& Snapshot : All)
			if (Snapshot.bAlive && Snapshot.LOD == EZombieLOD::Crowd && Snapshot.StunRemaining <= 0.0f)
				if (FZombieData* Zombie = Zombies.Find(Snapshot.Handle)) Zombie->Position += Zombie->Velocity * DeltaTime;
		return;
	}
	SteeringTime = 0.0f;
	std::unordered_map<uint64, std::vector<uint32>> Cells;
	for (uint32 Index = 0; Index < static_cast<uint32>(All.Num()); ++Index)
	{
		const FZombieData& Zombie = All[Index];
		if (!Zombie.bAlive) continue;
		Cells[CellKey(static_cast<int32>(std::floor(Zombie.Position.X)),
			static_cast<int32>(std::floor(Zombie.Position.Y)))].push_back(Index);
	}
	for (const FZombieData& Snapshot : All)
	{
		if (!Snapshot.bAlive || Snapshot.LOD != EZombieLOD::Crowd || Snapshot.StunRemaining > 0.0f) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		float Distance = Zombie->DistanceAlongPath;
		Splines.FindClosestDistance(Zombie->PathId, Zombie->Position, 12.0f, Distance);
		FVector Goal, Forward;
		const float StopDistance = std::max(0.0f, Splines.GetLength(Zombie->PathId) - 4.0f);
		if (!Splines.Evaluate(Zombie->PathId, std::min(Distance + 2.0f, StopDistance), Goal, Forward)) continue;
		Forward.Z = 0.0f;
		Forward = Forward.GetSafeNormal();
		Goal += FVector(-Forward.Y, Forward.X, 0.0f) * Zombie->LaneOffset;
		FVector Direction = Goal - Zombie->Position;
		Direction.Z = 0.0f;
		Direction = Direction.GetSafeNormal();
		FVector Separation = FVector::ZeroVector;
		float NearestAhead = std::numeric_limits<float>::infinity();
		const int32 X = static_cast<int32>(std::floor(Zombie->Position.X));
		const int32 Y = static_cast<int32>(std::floor(Zombie->Position.Y));
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const auto It = Cells.find(CellKey(X + DX, Y + DY));
				if (It == Cells.end()) continue;
				const auto& Neighbors = It->second;
				const size_t Step = std::max<size_t>(1, Neighbors.size() / 16);
				for (size_t Sample = Zombie->Handle.Index % Step; Sample < Neighbors.size(); Sample += Step)
				{
					const uint32 NeighborIndex = Neighbors[Sample];
					if (NeighborIndex == Zombie->Handle.Index) continue;
					FVector Away = Zombie->Position - All[NeighborIndex].Position;
					Away.Z = 0.0f;
					float Gap = Away.Size();
					if (Gap < 0.001f)
					{
						Away = FVector(Zombie->Handle.Index < NeighborIndex ? -0.01f : 0.01f, 0.0f, 0.0f);
						Gap = 0.01f;
					}
					if (Gap < 0.9f) Separation += Away * ((0.9f - Gap) / Gap);
					const float Ahead = -Away.Dot(Forward);
					if (Ahead > 0.0f && Ahead < 1.1f && Away.SizeSquared() - Ahead * Ahead < 0.36f)
						NearestAhead = std::min(NearestAhead, Ahead);
				}
			}
		const FVector Desired = (Direction + Separation * 1.25f).GetSafeNormal();
		const float SpeedScale = std::clamp((NearestAhead - 0.45f) / 0.55f, 0.0f, 1.0f);
		Zombie->Velocity = Desired * Zombie->MoveSpeed * SpeedScale;
		Zombie->Position += Zombie->Velocity * DeltaTime;
		Zombie->Position += Separation.GetClampedToMaxSize(0.2f);
		Zombie->Position.Z += (Goal.Z - Zombie->Position.Z) * std::clamp(DeltaTime * 2.0f, 0.0f, 1.0f);
		Zombie->DistanceAlongPath = Distance;
	}
}
