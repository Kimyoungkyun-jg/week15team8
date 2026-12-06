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

void FZombieCrowdMovement::Tick(FZombieDataStore& Zombies, const FZombieSplineSystem& Splines,
	const TArray<FVector>& Players, float DeltaTime)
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
	const float SteeringDt = SteeringTime;
	SteeringTime = 0.0f;
	std::unordered_map<uint64, std::vector<uint32>> Cells;
	for (uint32 Index = 0; Index < static_cast<uint32>(All.Num()); ++Index)
	{
		const FZombieData& Zombie = All[Index];
		if (!Zombie.bAlive) continue;
		Cells[CellKey(static_cast<int32>(std::floor(Zombie.Position.X)),
			static_cast<int32>(std::floor(Zombie.Position.Y)))].push_back(Index);
	}
	const float VelocityAlpha = std::clamp(SteeringDt * 8.0f, 0.0f, 1.0f);
	const float FacingAlpha = std::clamp(SteeringDt * 6.0f, 0.0f, 1.0f);
	for (const FZombieData& Snapshot : All)
	{
		if (!Snapshot.bAlive || Snapshot.LOD != EZombieLOD::Crowd || Snapshot.StunRemaining > 0.0f) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		float Distance = Zombie->DistanceAlongPath;
		Splines.FindClosestDistance(Zombie->PathId, Zombie->Position, 12.0f, Distance);
		const float PathLength = Splines.GetLength(Zombie->PathId);
		FVector Goal, Forward;
		if (!Splines.Evaluate(Zombie->PathId, std::min(Distance + 2.5f, PathLength), Goal, Forward)) continue;
		Forward.Z = 0.0f;
		Forward = Forward.GetSafeNormal();
		if (Forward.SizeSquared() < 0.001f) Forward = FVector::ForwardVector;
		const FVector SplineRight(-Forward.Y, Forward.X, 0.0f);
		const FVector LaneGoal = Goal + SplineRight * Zombie->LaneOffset;
		FVector ToGoal = LaneGoal - Zombie->Position;
		ToGoal.Z = 0.0f;
		const FVector ToGoalDir = ToGoal.GetSafeNormal();

		bool bHasPlayer = false;
		FVector NearestPlayer = FVector::ZeroVector;
		float BestPlayerDistSq = std::numeric_limits<float>::infinity();
		for (const FVector& PlayerPos : Players)
		{
			FVector Delta = PlayerPos - Zombie->Position;
			Delta.Z = 0.0f;
			const float DistSq = Delta.SizeSquared();
			if (DistSq < BestPlayerDistSq)
			{
				BestPlayerDistSq = DistSq;
				NearestPlayer = PlayerPos;
				bHasPlayer = true;
			}
		}
		const float PlayerDist = bHasPlayer ? std::sqrt(BestPlayerDistSq) : std::numeric_limits<float>::infinity();
		const bool bNearPathEnd = PathLength <= 0.1f || Distance >= PathLength - 6.0f;
		const bool bThreatApproach = bHasPlayer && (bNearPathEnd || PlayerDist <= 10.0f);

		FVector AdvanceDir = Forward;
		FVector TargetFacing = Forward;
		float ApproachScale = 1.0f;
		if (bThreatApproach)
		{
			// 경로 끝이나 근접 구간에서는 플레이어를 향해 일정 거리까지 위협적으로 접근한다
			FVector ToPlayer = NearestPlayer - Zombie->Position;
			ToPlayer.Z = 0.0f;
			const FVector ToPlayerDir = ToPlayer.SizeSquared() > 0.0001f ? ToPlayer.GetSafeNormal() : Forward;
			AdvanceDir = ToPlayerDir;
			TargetFacing = ToPlayerDir;
			const float ThreatRadius = 2.6f + static_cast<float>(Zombie->Handle.Index % 5u) * 0.35f;
			const float Margin = PlayerDist - ThreatRadius;
			ApproachScale = Margin > 0.0f ? std::clamp(Margin / 2.0f, 0.15f, 1.0f) : 0.0f;
		}
		else if (ToGoalDir.SizeSquared() > 0.001f)
		{
			// 경로 접선 비중을 높여 군중이 한 흐름으로 전진하게 유지한다
			AdvanceDir = (Forward * 0.65f + ToGoalDir * 0.35f).GetSafeNormal();
			TargetFacing = AdvanceDir;
		}
		const FVector AdvanceRight(-AdvanceDir.Y, AdvanceDir.X, 0.0f);

		FVector Separation = FVector::ZeroVector;
		float NearestAhead = std::numeric_limits<float>::infinity();
		const float MinGap = 0.85f;
		const int32 X = static_cast<int32>(std::floor(Zombie->Position.X));
		const int32 Y = static_cast<int32>(std::floor(Zombie->Position.Y));
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const std::unordered_map<uint64, std::vector<uint32>>::const_iterator It = Cells.find(CellKey(X + DX, Y + DY));
				if (It == Cells.end()) continue;
				const std::vector<uint32>& Neighbors = It->second;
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
						Away = AdvanceRight * (Zombie->Handle.Index < NeighborIndex ? -0.01f : 0.01f);
						Gap = 0.01f;
					}
					if (Gap < MinGap)
					{
						const float Weight = (MinGap - Gap) / MinGap;
						Separation += (Away / Gap) * Weight;
					}
					const float Ahead = -Away.Dot(AdvanceDir);
					if (Ahead > 0.0f && Ahead < 1.15f && Away.SizeSquared() - Ahead * Ahead < 0.36f)
						NearestAhead = std::min(NearestAhead, Ahead);
				}
			}

		// 분리력을 제한하고 측면 분산을 우선해 서로 비비며 뒤로 밀리지 않게 한다
		Separation = Separation.GetClampedToMaxSize(1.0f);
		const float SepForward = Separation.Dot(AdvanceDir);
		const FVector SepLateral = Separation - AdvanceDir * SepForward;
		const float SideSign = (Zombie->Handle.Index & 1u) ? 1.0f : -1.0f;
		const float FlankBias = (ApproachScale > 0.0f && NearestAhead < 1.0f)
			? (1.0f - std::clamp(NearestAhead, 0.0f, 1.0f)) * 0.45f : 0.0f;
		const float AheadScale = std::clamp((NearestAhead - 0.55f) / 0.55f, 0.15f, 1.0f);

		FVector TargetVelocity = FVector::ZeroVector;
		if (ApproachScale > 0.0f)
		{
			const float ForwardSpeed = Zombie->MoveSpeed * ApproachScale * AheadScale;
			const float BackDamp = std::min(0.0f, SepForward) * Zombie->MoveSpeed * 0.25f;
			TargetVelocity = AdvanceDir * (ForwardSpeed + BackDamp)
				+ (SepLateral + AdvanceRight * (SideSign * FlankBias)) * (Zombie->MoveSpeed * 0.55f);
			TargetVelocity = TargetVelocity.GetClampedToMaxSize(Zombie->MoveSpeed * 1.05f);
		}
		else
		{
			const float BackYield = std::min(0.0f, SepForward) * Zombie->MoveSpeed * 0.3f;
			TargetVelocity = SepLateral * (Zombie->MoveSpeed * 0.35f) + AdvanceDir * BackYield;
			TargetVelocity = TargetVelocity.GetClampedToMaxSize(Zombie->MoveSpeed * 0.45f);
		}

		Zombie->Velocity = Zombie->Velocity + (TargetVelocity - Zombie->Velocity) * VelocityAlpha;
		if (!bThreatApproach && Zombie->Velocity.SizeSquared() > 0.04f)
		{
			const FVector MoveDir = Zombie->Velocity.GetSafeNormal();
			if (MoveDir.Dot(AdvanceDir) > 0.25f)
				TargetFacing = (AdvanceDir * 0.7f + MoveDir * 0.3f).GetSafeNormal();
		}
		if (Zombie->FacingDirection.SizeSquared() < 0.001f)
		{
			Zombie->FacingDirection = TargetFacing;
		}
		else
		{
			FVector BlendedFacing = Zombie->FacingDirection + (TargetFacing - Zombie->FacingDirection) * FacingAlpha;
			if (BlendedFacing.SizeSquared() < 0.001f)
				BlendedFacing = Zombie->FacingDirection + AdvanceRight * (SideSign * 0.1f);
			Zombie->FacingDirection = BlendedFacing.GetSafeNormal();
		}

		Zombie->Position += Zombie->Velocity * DeltaTime;
		Zombie->Position.Z += (Goal.Z - Zombie->Position.Z) * std::clamp(SteeringDt * 4.0f, 0.0f, 1.0f);
		Zombie->DistanceAlongPath = Distance;
	}
}
