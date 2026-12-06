#include "EnginePCH.h"
#include "Game/ZombieLODManager.h"
#include "Game/ZombieSplineSystem.h"
#include "GameFramework/Actor/ZombieActor.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <limits>

namespace
{
	struct FCandidate { FZombieHandle Handle; float DistanceSquared; };
	float NearestDistanceSquared(const FVector& Position, const TArray<FVector>& Players)
	{
		float Best = std::numeric_limits<float>::infinity();
		for (const FVector& Player : Players)
			Best = std::min(Best, (Position - Player).SizeSquared());
		return Best;
	}
}

void FZombieLODManager::Tick(float DeltaTime, FZombieDataStore& Zombies, const FZombieSplineSystem& Splines,
	const TArray<FVector>& Players,
	int32 MaxCombat, const std::function<AZombieActor*(const FZombieData&)>& Acquire)
{
	if (Players.IsEmpty() || !Acquire || !std::isfinite(DeltaTime)) return;
	EvaluationTime += std::max(0.0f, DeltaTime);
	if (EvaluationTime < 0.2f) return;
	EvaluationTime = 0.0f;
	int32 CombatCount = 0;
	int32 TransitionBudget = 16;
	std::vector<FCandidate> Candidates;
	std::vector<FCandidate> CombatCandidates;
	const auto Demote = [](FZombieData& Zombie)
		{
			Zombie.Position = Zombie.CombatActor->GetActorLocation();
			Zombie.Velocity = Zombie.PathId == 0 ? FVector::ZeroVector : Zombie.CombatActor->GetVelocity();
			const float YawRad = Zombie.CombatActor->GetActorRotation().Yaw * (PI / 180.0f);
			Zombie.FacingDirection = FVector(std::cos(YawRad), std::sin(YawRad), 0.0f);
			Zombie.Health = Zombie.CombatActor->GetHealth();
			Zombie.CombatActor->DeactivateToPool();
			Zombie.CombatActor = nullptr;
			Zombie.LOD = EZombieLOD::Crowd;
		};
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || Snapshot.bDropping) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		const float DistanceSquared = NearestDistanceSquared(Zombie->Position, Players);
		if (Zombie->LOD == EZombieLOD::Combat)
		{
			if (Zombie->CombatActor && DistanceSquared > 25.0f * 25.0f && TransitionBudget > 0 &&
				Zombie->CombatActor->CanLeaveCombatLOD())
			{
				Demote(*Zombie);
				--TransitionBudget;
			}
			else
			{
				++CombatCount;
				CombatCandidates.push_back({ Zombie->Handle, DistanceSquared });
			}
			continue;
		}
		if (Zombie->LOD == EZombieLOD::Spline && DistanceSquared <= 100.0f * 100.0f)
			Zombie->LOD = EZombieLOD::Crowd;
		else if (Zombie->LOD == EZombieLOD::Crowd && DistanceSquared > 110.0f * 110.0f)
		{
			float PathDistance = 0.0f;
			if (Splines.FindClosestDistance(Zombie->PathId, Zombie->Position, 2.0f, PathDistance))
			{
				Zombie->DistanceAlongPath = PathDistance;
				Zombie->LOD = EZombieLOD::Spline;
			}
		}
		if (DistanceSquared <= 20.0f * 20.0f)
			Candidates.push_back({ Zombie->Handle, DistanceSquared });
	}
	std::sort(Candidates.begin(), Candidates.end(), [](const FCandidate& A, const FCandidate& B)
		{ return A.DistanceSquared < B.DistanceSquared; });
	std::sort(CombatCandidates.begin(), CombatCandidates.end(), [](const FCandidate& A, const FCandidate& B)
		{ return A.DistanceSquared > B.DistanceSquared; });
	size_t FarthestCombat = 0;
	for (const FCandidate& Candidate : Candidates)
	{
		if (TransitionBudget <= 0) break;
		if (CombatCount >= MaxCombat)
		{
			if (TransitionBudget < 2) break;
			while (FarthestCombat < CombatCandidates.size())
			{
				const FCandidate& Farthest = CombatCandidates[FarthestCombat++];
				if (std::sqrt(Farthest.DistanceSquared) <= std::sqrt(Candidate.DistanceSquared) + 2.0f)
					break;
				FZombieData* Victim = Zombies.Find(Farthest.Handle);
				if (!Victim || !Victim->CombatActor || !Victim->CombatActor->CanLeaveCombatLOD()) continue;
				Demote(*Victim);
				--CombatCount;
				--TransitionBudget;
				break;
			}
			if (CombatCount >= MaxCombat) break;
		}
		FZombieData* Zombie = Zombies.Find(Candidate.Handle);
		if (!Zombie || Zombie->LOD == EZombieLOD::Combat) continue;
		AZombieActor* Actor = Acquire(*Zombie);
		if (!Actor) break;
		Actor->SetHealth(Zombie->Health);
		Zombie->CombatActor = Actor;
		Zombie->LOD = EZombieLOD::Combat;
		++CombatCount;
		--TransitionBudget;
	}
}
