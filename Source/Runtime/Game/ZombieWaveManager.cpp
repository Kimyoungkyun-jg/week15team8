#include "EnginePCH.h"
#include "Game/ZombieWaveManager.h"
#include "Game/World/ZombieSpawnPoint.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/GameTypes.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Navigation/NavigationSystem.h"
#include "Render/LineBatcher.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>

bool FZombieWaveManager::StartWave(AZombieWaveTrigger& Trigger, const TArray<AZombieSpawnPoint*>& Points,
	const TArray<AZombieWaveWaypoint*>& Waypoints,
	const FVector& Goal, const FNavigationSystem& Navigation)
{
	if (Points.IsEmpty() || Trigger.TotalZombies < 0 ||
		(Trigger.TotalZombies == 0 && !Trigger.HasSpecialSpawns()) ||
		!std::isfinite(Trigger.SpawnPerSecond) ||
		Trigger.SpawnPerSecond <= 0.0f)
		return false;
	for (const FActiveWave& Wave : Waves)
		if (Wave.Trigger == &Trigger) return false;
	FActiveWave Wave;
	Wave.Trigger = &Trigger;
	Wave.Goal = Goal;
	Wave.SpecialRemaining = { std::max(0, Trigger.SmokerCount), std::max(0, Trigger.HunterCount),
		std::max(0, Trigger.SpitterCount), std::max(0, Trigger.ChargerCount),
		std::max(0, Trigger.TankCount), std::max(0, Trigger.JockeyCount) };
	const bool bLogPathFailures = PathFailureLogCooldown <= 0.0f;
	bool bAnyPathFailure = false;
	for (AZombieSpawnPoint* Point : Points)
	{
		if (!Point || Point->WaveId != Trigger.WaveId) continue;
		TArray<AZombieWaveWaypoint*> RouteActors;
		if (!Point->RouteId.empty())
		{
			for (AZombieWaveWaypoint* Waypoint : Waypoints)
				if (Waypoint && Waypoint->RouteId == Point->RouteId) RouteActors.Add(Waypoint);
			std::sort(RouteActors.begin(), RouteActors.end(), [](const auto* A, const auto* B)
				{ return A->Order < B->Order; });
			if (RouteActors.IsEmpty())
			{
				bAnyPathFailure = true;
				if (bLogPathFailures)
					KRS_LOG(Warning, "[ZombieWave] {} has no waypoints for route {}", Point->GetName(), Point->RouteId);
				continue;
			}
			bool bDuplicateOrder = false;
			for (int32 Index = 1; Index < RouteActors.Num(); ++Index)
				if (RouteActors[Index - 1]->Order == RouteActors[Index]->Order) bDuplicateOrder = true;
			if (bDuplicateOrder)
			{
				bAnyPathFailure = true;
				if (bLogPathFailures)
					KRS_LOG(Warning, "[ZombieWave] {} route {} has duplicate waypoint orders", Point->GetName(), Point->RouteId);
				continue;
			}
		}
		TArray<FVector> Route;
		for (const AZombieWaveWaypoint* Waypoint : RouteActors) Route.Add(Waypoint->GetActorLocation());
		const FVector PathStart = Point->bDropFromRoof
			? Point->GetDropLandingLocation() : Point->GetActorLocation();
		FVector DropStart = FVector::ZeroVector;
		if (Point->bDropFromRoof) DropStart = Point->GetDropStartLocation();
		if (Point->bDropFromRoof && DropStart.Z - PathStart.Z < 2.0f)
		{
			bAnyPathFailure = true;
			if (bLogPathFailures)
				KRS_LOG(Warning, "[ZombieWave] {} roof spawn point {} needs a ground landing position", Trigger.WaveId, Point->GetName());
			continue;
		}
		int32 FailedSegment = -1;
		const uint32 PathId = Splines.AddNavPathVia(Navigation, PathStart, Route, Goal, &FailedSegment);
		if (PathId == 0)
		{
			bAnyPathFailure = true;
			// 경로 생성 실패 지점 기록
			if (bLogPathFailures)
			{
				if (FailedSegment >= 0 && FailedSegment < RouteActors.Num())
					KRS_LOG(Warning, "[ZombieWave] {} cannot reach waypoint {} (order {})", Point->GetName(),
						RouteActors[FailedSegment]->GetName(), RouteActors[FailedSegment]->Order);
				else
					KRS_LOG(Warning, "[ZombieWave] {} spawn point {} has no nav path to goal", Trigger.WaveId, Point->GetName());
			}
			continue;
		}
		Wave.Points.Add(Point);
		Wave.PathIds.Add(PathId);
		Wave.Routes.Add(std::move(Route));
		Wave.LastSpawned.Add(FZombieHandle{});
		Wave.DropStarts.Add(DropStart);
		Wave.DropSpawnCooldowns.Add(0.0f);
	}
	if (bLogPathFailures && bAnyPathFailure) PathFailureLogCooldown = 5.0f;
	if (Wave.Points.IsEmpty())
	{
		return false;
	}
	Wave.Id = NextWaveId++;
	if (NextWaveId == 0) ++NextWaveId;
	Waves.Add(std::move(Wave));
	return true;
}

bool FZombieWaveManager::SpawnAmbientZombie(const FVector& Position, float YawDegrees)
{
	if (!std::isfinite(Position.X) || !std::isfinite(Position.Y) || !std::isfinite(Position.Z) ||
		!std::isfinite(YawDegrees) || Zombies.GetAliveCount() >= FZombieDataStore::MaxAliveZombies)
	{
		return false;
	}
	const float MoveSpeed = std::isfinite(GameTuning::ZombieWalkSpeed) && GameTuning::ZombieWalkSpeed > 0.0f
		? GameTuning::ZombieWalkSpeed : 4.0f;
	const float HealthValue = GameTuning::ZombieMaxHealth;
	const int32 Health = std::isfinite(HealthValue)
		? static_cast<int32>(std::lround(std::clamp(HealthValue, 1.0f, 1000000.0f))) : 100;
	const FZombieHandle Handle = Zombies.Create(Position, Health, MoveSpeed);
	FZombieData* Zombie = Zombies.Find(Handle);
	if (!Zombie) return false;
	const float SpeedVariation = 0.90f + static_cast<float>((Handle.Index * 17u) % 5u) * 0.05f;
	Zombie->MoveSpeed = MoveSpeed * SpeedVariation;
	Zombie->LOD = EZombieLOD::Crowd;
	Zombie->WaveId = 0;
	Zombie->PathId = 0;
	Zombie->Velocity = FVector::ZeroVector;
	const float YawRad = YawDegrees * (PI / 180.0f);
	Zombie->FacingDirection = FVector(std::cos(YawRad), std::sin(YawRad), 0.0f);
	// 걷기 포즈의 서 있는 프레임으로 고정
	Zombie->AnimationPhase = 0.0f;
	return true;
}

void FZombieWaveManager::DrawDebug(FLineBatcher& Lines) const
{
	Splines.DrawDebug(Lines);
	for (const FActiveWave& Wave : Waves)
		for (int32 Index = 0; Index < Wave.Points.Num(); ++Index)
		{
			if (!Wave.Points[Index] || !Wave.Points[Index]->bDropFromRoof) continue;
			FVector Landing, Direction;
			if (Splines.Evaluate(Wave.PathIds[Index], 0.0f, Landing, Direction))
				Lines.AddLine(Wave.DropStarts[Index], Landing, FVector4(1.0f, 0.3f, 0.2f, 1.0f));
		}
}

int32 FZombieWaveManager::GetPendingSpecialCount() const
{
	int32 Count = 0;
	for (const FActiveWave& Wave : Waves)
		for (int32 Remaining : Wave.SpecialRemaining)
			Count += std::min(std::max(0, Remaining), 100 - Count);
	return Count;
}

void FZombieWaveManager::UpdateGoals(const TArray<FVector>& Players,
	const FNavigationSystem& Navigation, float DeltaTime)
{
	LastPlayers = Players;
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
			if (!Wave.Points[Index]) continue;
			const FVector PathStart = Wave.Points[Index]->bDropFromRoof
				? Wave.Points[Index]->GetDropLandingLocation() : Wave.Points[Index]->GetActorLocation();
			if (!Splines.ReplaceNavPathVia(Wave.PathIds[Index], Navigation, PathStart,
				Wave.Routes[Index], Goal)) continue;
			bUpdated = true;
			for (const FZombieData& Snapshot : Zombies.GetAll())
			{
				if (!Snapshot.bAlive || Snapshot.bDropping || Snapshot.PathId != Wave.PathIds[Index] ||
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

void FZombieWaveManager::Tick(float DeltaTime,
	const std::function<AZombieActor*(int32, const FVector&, const FVector&)>& SpawnSpecial)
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
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || !Snapshot.bDropping) continue;
		FZombieData* Zombie = Zombies.Find(Snapshot.Handle);
		if (!Zombie) continue;
		const FVector Previous = Zombie->Position;
		Zombie->DropElapsed = std::min(Zombie->DropDuration, Zombie->DropElapsed + DeltaTime);
		const float Alpha = Zombie->DropElapsed / Zombie->DropDuration;
		Zombie->Position = Zombie->DropStart + (Zombie->DropLanding - Zombie->DropStart) * Alpha;
		Zombie->Position.Z = Zombie->DropStart.Z +
			(Zombie->DropLanding.Z - Zombie->DropStart.Z) * Alpha * Alpha;
		Zombie->Velocity = (Zombie->Position - Previous) / DeltaTime;
		if (Zombie->DropElapsed >= Zombie->DropDuration)
		{
			Zombie->Position = Zombie->DropLanding;
			Zombie->bDropping = false;
			Zombie->DistanceAlongPath = 0.0f;
		}
	}
	Splines.Advance(Zombies, DeltaTime);
	CrowdMovement.Tick(Zombies, Splines, LastPlayers, DeltaTime);
	for (const FZombieData& Snapshot : Zombies.GetAll())
	{
		if (!Snapshot.bAlive || Snapshot.bDropping || Snapshot.LOD == EZombieLOD::Combat) continue;
		if (FZombieData* Zombie = Zombies.Find(Snapshot.Handle))
		{
			// 정지한 대기 군중은 서 있는 포즈 유지
			if (Zombie->PathId == 0 && Zombie->Velocity.SizeSquared() < 0.01f)
			{
				Zombie->AnimationPhase = 0.0f;
				continue;
			}
			// 핸들마다 0.9~1.1배로 박자를 달리해 군중이 같이 움직이지 않게 한다
			const float SpeedRatio = Zombie->MoveSpeed > 0.01f
				? std::clamp(Zombie->Velocity.Size() / Zombie->MoveSpeed, 0.25f, 1.15f) : 0.25f;
			const float RateScale = 0.9f + static_cast<float>((Snapshot.Handle.Index * 13u) % 21u) * 0.01f;
			Zombie->AnimationPhase = std::fmod(Zombie->AnimationPhase + DeltaTime * 1.5f * RateScale * SpeedRatio, 1.0f);
		}
	}
	const auto HasPendingSpecials = [](const FActiveWave& Wave)
		{
			return std::any_of(Wave.SpecialRemaining.begin(), Wave.SpecialRemaining.end(),
				[](int32 Count) { return Count > 0; });
		};
	for (FActiveWave& Wave : Waves)
	{
		for (float& Cooldown : Wave.DropSpawnCooldowns)
			Cooldown = std::max(0.0f, Cooldown - DeltaTime);
		Wave.SpecialSpawnCooldown = std::max(0.0f, Wave.SpecialSpawnCooldown - DeltaTime);
		if (!Wave.Trigger || Wave.Points.IsEmpty() ||
			(Wave.Spawned >= Wave.Trigger->TotalZombies && !HasPendingSpecials(Wave))) continue;
		Wave.SpawnCredit = std::min(32.0f, Wave.SpawnCredit + DeltaTime * Wave.Trigger->SpawnPerSecond);
		while (Wave.SpawnCredit >= 1.0f &&
			(Wave.Spawned < Wave.Trigger->TotalZombies || HasPendingSpecials(Wave)))
		{
			const bool bPendingSpecial = HasPendingSpecials(Wave);
			uint32 PathId = 0;
			int32 SpawnPointIndex = -1;
			bool bBlockedNormal = false;
			FVector Position, Direction;
			for (int32 Attempt = 0; Attempt < Wave.Points.Num(); ++Attempt)
			{
				const uint32 PointIndex = Wave.NextPoint % static_cast<uint32>(Wave.Points.Num());
				++Wave.NextPoint;
				if (!Wave.Points[PointIndex] || !Splines.Evaluate(Wave.PathIds[PointIndex], 0.0f, Position, Direction)) continue;
				if (Wave.Points[PointIndex]->bDropFromRoof && Wave.DropSpawnCooldowns[PointIndex] > 0.0f) continue;
				const FZombieData* Previous = Zombies.Find(Wave.LastSpawned[PointIndex]);
				const FVector PreviousStart = Position + FVector(-Direction.Y, Direction.X, 0.0f).GetSafeNormal() *
					(Previous ? Previous->LaneOffset : 0.0f);
				const bool bBlocked = !Wave.Points[PointIndex]->bDropFromRoof && Previous &&
					(Previous->Position - PreviousStart).SizeSquared() < 1.0f;
				if (bBlocked && !bPendingSpecial) continue;
				PathId = Wave.PathIds[PointIndex];
				SpawnPointIndex = static_cast<int32>(PointIndex);
				bBlockedNormal = bBlocked;
				break;
			}
			if (PathId == 0)
			{
				Wave.SpawnCredit = std::min(Wave.SpawnCredit, 1.0f);
				break;
			}
			if (bPendingSpecial && Wave.SpecialSpawnCooldown <= 0.0f && SpawnSpecial)
			{
				const FVector Right(-Direction.Y, Direction.X, 0.0f);
				const FVector LateralOffset = Right.GetSafeNormal() *
					(static_cast<float>(Wave.SpecialSpawned % 5 - 2) * 0.55f);
				const FVector SpecialLanding = Position + LateralOffset;
				const bool bRoofDrop = Wave.Points[SpawnPointIndex]->bDropFromRoof;
				const FVector SpecialStart = bRoofDrop
					? Wave.DropStarts[SpawnPointIndex] + LateralOffset : SpecialLanding;
				bool bSpawnedSpecial = false;
				for (uint32 Attempt = 0; Attempt < Wave.SpecialRemaining.size(); ++Attempt)
				{
					const uint32 TypeIndex = (Wave.NextSpecialType + Attempt) % Wave.SpecialRemaining.size();
					if (Wave.SpecialRemaining[TypeIndex] <= 0) continue;
					AZombieActor* Special = SpawnSpecial(static_cast<int32>(TypeIndex + 1), SpecialStart, Direction);
					if (!Special) continue;
					Special->StartWaveEntry(bRoofDrop, SpecialStart, SpecialLanding, Wave.Routes[SpawnPointIndex]);
					if (bRoofDrop) Wave.DropSpawnCooldowns[SpawnPointIndex] = 0.35f;
					--Wave.SpecialRemaining[TypeIndex];
					Wave.NextSpecialType = (TypeIndex + 1) % Wave.SpecialRemaining.size();
					++Wave.SpecialSpawned;
					Wave.SpecialSpawnCooldown = 0.3f;
					--Wave.SpawnCredit;
					bSpawnedSpecial = true;
					break;
				}
				if (bSpawnedSpecial)
				{
					if (Wave.Spawned == Wave.Trigger->TotalZombies && !HasPendingSpecials(Wave))
						KRS_LOG(Info, "[ZombieWave] {} completed: {} common, {} special",
							Wave.Trigger->WaveId, Wave.Spawned, Wave.SpecialSpawned);
					continue;
				}
			}
			if (Wave.Spawned >= Wave.Trigger->TotalZombies ||
				Zombies.GetAliveCount() >= FZombieDataStore::MaxAliveZombies || bBlockedNormal)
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
			const FVector PlanarDirection(Direction.X, Direction.Y, 0.0f);
			if (PlanarDirection.SizeSquared() > 0.0001f)
				Zombie->FacingDirection = PlanarDirection.GetSafeNormal();
			if (Wave.Points[SpawnPointIndex]->bDropFromRoof)
			{
				Zombie->DropLanding = Zombie->Position;
				Zombie->DropStart = Wave.DropStarts[SpawnPointIndex];
				Zombie->DropStart += FVector(-Direction.Y, Direction.X, 0.0f).GetSafeNormal() * Zombie->LaneOffset;
				Zombie->Position = Zombie->DropStart;
				Zombie->Velocity = FVector::ZeroVector;
				Zombie->DropDuration = std::sqrt(2.0f * (Zombie->DropStart.Z - Zombie->DropLanding.Z) / 9.81f);
				Zombie->bDropping = true;
				Wave.DropSpawnCooldowns[SpawnPointIndex] = 0.35f;
			}
			Wave.LastSpawned[SpawnPointIndex] = Handle;
			Zombie->AnimationPhase = static_cast<float>((Handle.Index * 37u) % 100u) / 100.0f;
			--Wave.SpawnCredit;
			++Wave.Spawned;
			if (Wave.Spawned == Wave.Trigger->TotalZombies && !HasPendingSpecials(Wave))
				KRS_LOG(Info, "[ZombieWave] {} completed: {} common, {} special",
					Wave.Trigger->WaveId, Wave.Spawned, Wave.SpecialSpawned);
		}
	}
}
