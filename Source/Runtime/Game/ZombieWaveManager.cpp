#include "EnginePCH.h"
#include "Game/ZombieWaveManager.h"
#include "Game/World/ZombieSpawnPoint.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/GameTypes.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Navigation/NavigationSystem.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>

bool FZombieWaveManager::StartWave(AZombieWaveTrigger& Trigger, const TArray<AZombieSpawnPoint*>& Points,
	const FVector& Goal, const FNavigationSystem& Navigation)
{
	if (Points.IsEmpty() || Trigger.TotalZombies <= 0 || !std::isfinite(Trigger.SpawnPerSecond) ||
		Trigger.SpawnPerSecond <= 0.0f)
		return false;
	for (const FActiveWave& Wave : Waves)
		if (Wave.Trigger == &Trigger) return false;
	FActiveWave Wave;
	Wave.Trigger = &Trigger;
	Wave.Goal = Goal;
	const bool bLogPathFailures = PathFailureLogCooldown <= 0.0f;
	for (AZombieSpawnPoint* Point : Points)
	{
		if (!Point || Point->WaveId != Trigger.WaveId) continue;
		const uint32 PathId = Splines.AddNavPath(Navigation, Point->GetActorLocation(), Goal);
		if (PathId == 0)
		{
			// 경로 생성 실패 지점 기록
			if (bLogPathFailures)
				KRS_LOG(Warning, "[ZombieWave] {} spawn point {} has no nav path to goal", Trigger.WaveId, Point->GetName());
			continue;
		}
		Wave.Points.Add(Point);
		Wave.PathIds.Add(PathId);
		Wave.LastSpawned.Add(FZombieHandle{});
	}
	if (Wave.Points.IsEmpty())
	{
		if (bLogPathFailures) PathFailureLogCooldown = 5.0f;
		return false;
	}
	Wave.Id = NextWaveId++;
	if (NextWaveId == 0) ++NextWaveId;
	Waves.Add(std::move(Wave));
	return true;
}

void FZombieWaveManager::UpdateGoals(const TArray<FVector>& Players,
	const FNavigationSystem& Navigation, float DeltaTime)
{
	if (Players.IsEmpty() || !std::isfinite(DeltaTime)) return;
	for (FActiveWave& Wave : Waves)
	{
		if (!Wave.Trigger) continue;
		Wave.RepathTime += DeltaTime;
		if (Wave.RepathTime < 5.0f) continue;
		Wave.RepathTime = 0.0f;
		FVector Goal = Players[0];
		float Best = (Goal - Wave.Trigger->GetActorLocation()).SizeSquared();
		for (const FVector& Player : Players)
		{
			const float Distance = (Player - Wave.Trigger->GetActorLocation()).SizeSquared();
			if (Distance < Best) { Best = Distance; Goal = Player; }
		}
		if ((Goal - Wave.Goal).SizeSquared() < 9.0f) continue;
		bool bUpdated = false;
		for (int32 Index = 0; Index < Wave.Points.Num(); ++Index)
		{
			if (!Wave.Points[Index] || !Splines.ReplaceNavPath(Wave.PathIds[Index], Navigation,
				Wave.Points[Index]->GetActorLocation(), Goal)) continue;
			bUpdated = true;
			for (const FZombieData& Snapshot : Zombies.GetAll())
			{
				if (!Snapshot.bAlive || Snapshot.PathId != Wave.PathIds[Index] ||
					Snapshot.LOD == EZombieLOD::Combat) continue;
				FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
				float Distance = 0.0f;
				if (Zombie && Splines.FindClosestDistance(Zombie->PathId, Zombie->Position, 12.0f, Distance))
					Zombie->DistanceAlongPath = Distance;
				else if (Zombie) Zombie->LOD = EZombieLOD::Crowd;
			}
		}
		if (bUpdated) Wave.Goal = Goal;
	}
}

void FZombieWaveManager::Tick(float DeltaTime)
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) return;
	PathFailureLogCooldown = std::max(0.0f, PathFailureLogCooldown - DeltaTime);
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || !Snapshot.CombatActor) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		if (!Zombie->CombatActor->IsPooledActive() || Zombie->CombatActor->IsDead())
		{
			Zombies.Remove(Zombie->Handle);
			continue;
		}
		Zombie->Position = Zombie->CombatActor->GetActorLocation();
		Zombie->Health = Zombie->CombatActor->GetHealth();
	}
	for (const FZombieData& Snapshot : Zombies.GetAll())
		if (Snapshot.bAlive && Snapshot.StunRemaining > 0.0f)
			if (FZombieData* Zombie = Zombies.Find(Snapshot.Handle))
				Zombie->StunRemaining = std::max(0.0f, Zombie->StunRemaining - DeltaTime);
	Splines.Advance(Zombies, DeltaTime);
	CrowdMovement.Tick(Zombies, Splines, DeltaTime);
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || Snapshot.LOD == EZombieLOD::Combat) continue;
		if (FZombieData* Zombie = Zombies.Find(Snapshot.Handle))
			Zombie->AnimationPhase = std::fmod(Zombie->AnimationPhase + DeltaTime * 1.5f, 1.0f);
	}
	for (FActiveWave& Wave : Waves)
	{
		if (!Wave.Trigger || Wave.Points.IsEmpty() || Wave.Spawned >= Wave.Trigger->TotalZombies ||
			Zombies.GetAliveCount() >= FZombieDataStore::MaxAliveZombies) continue;
		Wave.SpawnCredit = std::min(32.0f, Wave.SpawnCredit + DeltaTime * Wave.Trigger->SpawnPerSecond);
		while (Wave.SpawnCredit >= 1.0f && Wave.Spawned < Wave.Trigger->TotalZombies &&
			Zombies.GetAliveCount() < FZombieDataStore::MaxAliveZombies)
		{
			uint32 PathId = 0;
			int32 SpawnPointIndex = -1;
			FVector Position, Direction;
			for (int32 Attempt = 0; Attempt < Wave.Points.Num(); ++Attempt)
			{
				const uint32 PointIndex = Wave.NextPoint % static_cast<uint32>(Wave.Points.Num());
				++Wave.NextPoint;
				if (!Wave.Points[PointIndex] || !Splines.Evaluate(Wave.PathIds[PointIndex], 0.0f, Position, Direction)) continue;
				const FZombieData* Previous = Zombies.Find(Wave.LastSpawned[PointIndex]);
				const FVector PreviousStart = Position + FVector(-Direction.Y, Direction.X, 0.0f).GetSafeNormal() *
					(Previous ? Previous->LaneOffset : 0.0f);
				if (Previous && (Previous->Position - PreviousStart).SizeSquared() < 1.0f) continue;
				PathId = Wave.PathIds[PointIndex];
				SpawnPointIndex = static_cast<int32>(PointIndex);
				break;
			}
			if (PathId == 0)
			{
				Wave.SpawnCredit = std::min(Wave.SpawnCredit, 1.0f);
				break;
			}
			const float MoveSpeed = std::isfinite(GameTuning::ZombieWalkSpeed) && GameTuning::ZombieWalkSpeed > 0.0f
				? GameTuning::ZombieWalkSpeed : 4.0f;
			const float HealthValue = GameTuning::ZombieMaxHealth;
			const int32 Health = std::isfinite(HealthValue)
				? static_cast<int32>(std::lround(std::clamp(HealthValue, 1.0f, 1000000.0f))) : 100;
			const float SpeedVariation = 0.90f + static_cast<float>((Wave.Spawned * 17) % 5) * 0.05f;
			const FZombieHandle Handle = Zombies.Create(Position, Health, MoveSpeed * SpeedVariation);
			FZombieData* Zombie = Zombies.Find(Handle);
			if (!Zombie)
			{
				Wave.SpawnCredit = std::min(Wave.SpawnCredit, 1.0f);
				break;
			}
			Zombie->WaveId = Wave.Id;
			Zombie->PathId = PathId;
			Zombie->LaneOffset = static_cast<float>(static_cast<int32>(Handle.Index % 5u) - 2) * 0.55f;
			Zombie->Position += FVector(-Direction.Y, Direction.X, 0.0f).GetSafeNormal() * Zombie->LaneOffset;
			Zombie->Velocity = Direction * Zombie->MoveSpeed;
			Wave.LastSpawned[SpawnPointIndex] = Handle;
			Zombie->AnimationPhase = static_cast<float>((Handle.Index * 37u) % 100u) / 100.0f;
			--Wave.SpawnCredit;
			++Wave.Spawned;
			if (Wave.Spawned == Wave.Trigger->TotalZombies)
				KRS_LOG(Info, "[ZombieWave] {} completed spawning {} zombies", Wave.Trigger->WaveId, Wave.Spawned);
		}
	}
}
