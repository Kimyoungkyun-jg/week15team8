#include "EnginePCH.h"
#include "Game/ZombieWaveManager.h"
#include "Game/World/ZombieSpawnPoint.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/GameTypes.h"
#include "GameFramework/Actor/ZombieActor.h"
#include <algorithm>
#include <cmath>

bool FZombieWaveManager::StartWave(AZombieWaveTrigger& Trigger, const TArray<AZombieSpawnPoint*>& Points)
{
	if (Points.IsEmpty() || Trigger.TotalZombies <= 0 || !std::isfinite(Trigger.SpawnPerSecond) ||
		Trigger.SpawnPerSecond <= 0.0f)
		return false;
	for (const FActiveWave& Wave : Waves)
		if (Wave.Trigger == &Trigger) return false;
	FActiveWave& Wave = Waves.AddDefaulted_GetRef();
	Wave.Trigger = &Trigger;
	for (AZombieSpawnPoint* Point : Points)
		if (Point && Point->WaveId == Trigger.WaveId) Wave.Points.Add(Point);
	if (Wave.Points.IsEmpty())
	{
		Waves.RemoveAt(Waves.Num() - 1);
		return false;
	}
	return true;
}

void FZombieWaveManager::Tick(float DeltaTime, const std::function<AZombieActor*(AZombieSpawnPoint&)>& Spawn)
{
	if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f || !Spawn) return;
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
	Splines.Advance(Zombies, DeltaTime);
	for (FActiveWave& Wave : Waves)
	{
		if (!Wave.Trigger || Wave.Points.IsEmpty() || Wave.Spawned >= Wave.Trigger->TotalZombies ||
			Zombies.GetAliveCount() >= FZombieDataStore::MaxAliveZombies) continue;
		Wave.SpawnCredit = std::min(4.0f, Wave.SpawnCredit + DeltaTime * Wave.Trigger->SpawnPerSecond);
		while (Wave.SpawnCredit >= 1.0f && Wave.Spawned < Wave.Trigger->TotalZombies &&
			Zombies.GetAliveCount() < FZombieDataStore::MaxAliveZombies)
		{
			AZombieActor* SpawnedActor = nullptr;
			for (int32 Attempt = 0; Attempt < Wave.Points.Num(); ++Attempt)
			{
				AZombieSpawnPoint* Point = Wave.Points[Wave.NextPoint % Wave.Points.Num()];
				++Wave.NextPoint;
				if (Point && (SpawnedActor = Spawn(*Point))) break;
			}
			if (!SpawnedActor) { Wave.SpawnCredit = std::min(Wave.SpawnCredit, 1.0f); break; }
			const float MoveSpeed = std::isfinite(GameTuning::ZombieWalkSpeed) && GameTuning::ZombieWalkSpeed > 0.0f
				? GameTuning::ZombieWalkSpeed : 4.0f;
			const FZombieHandle Handle = Zombies.Create(SpawnedActor->GetActorLocation(),
				SpawnedActor->GetHealth(), MoveSpeed);
			FZombieData* Zombie = Zombies.Find(Handle);
			if (!Zombie)
			{
				SpawnedActor->DeactivateToPool();
				Wave.SpawnCredit = std::min(Wave.SpawnCredit, 1.0f);
				break;
			}
			Zombie->LOD = EZombieLOD::Combat;
			Zombie->CombatActor = SpawnedActor;
			--Wave.SpawnCredit;
			++Wave.Spawned;
			if (Wave.Spawned == Wave.Trigger->TotalZombies)
				KRS_LOG(Info, "[ZombieWave] {} completed spawning {} zombies", Wave.Trigger->WaveId, Wave.Spawned);
		}
	}
	HitQuery.Rebuild(Zombies);
}
