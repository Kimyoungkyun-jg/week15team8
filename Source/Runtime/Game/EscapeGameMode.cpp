#include "EnginePCH.h"
#include "Game/EscapeGameMode.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorPlayerController.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/EscapeHUD.h"
#include "Game/GameTuningLua.h"
#include "Game/GameTypes.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Game/World/ZombieSpawnPoint.h"
#include "Game/World/SaferoomDoorActor.h"
#include "Game/World/SaferoomVolume.h"
#include "Game/World/HeliFinaleRadio.h"
#include "Game/World/ZombieWaveTrigger.h"
#include "Game/ZombieCrowdPresenter.h"
#include "Components/CapsuleComponent.h"
#include "LevelSequence/LevelSequenceActor.h"
#include "Game/CommonZombieAppearance.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Actor/SmokerZombie.h"
#include "GameFramework/Actor/HunterZombie.h"
#include "GameFramework/Actor/SpitterZombie.h"
#include "GameFramework/Actor/ChargerZombie.h"
#include "GameFramework/Actor/TankZombie.h"
#include "GameFramework/Actor/JockeyZombie.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameSession.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Navigation/NavigationSystem.h"
#include "Collision/CollisionQueryParams.h"
#include "Engine/GameplayStatics.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include <cfloat>
#include <random>
#include <iterator>

namespace
{
	constexpr int32 ZombiePoolCapacity[] = { 100, 100, 100, 100, 100, 100, 100 };
	constexpr int32 SpecialZombieTypeCount = 6;   // 1 스모커 ~ 6 자키
	std::mt19937 SpawnRandom(std::random_device{}());

	// 차저 스폰 자리: 가장 가까운 생존자에게서 8~13m, 어느 생존자 눈에도 보이지 않고(시야각 밖이거나 벽에 가림)
	// 내비게이션으로 거의 곧장 걸어갈 수 있는 곳. 거기서 나타나 곧바로 포효하고 돌진한다.
	// (L4D2 Director가 특수 감염자를 생존자 시야 밖에 뽑는 방식. UE라면 EQS 쿼리로 후보점을 만들고 거르는 일이다)
	bool FindHiddenChargerSpawn(UWorld* World, const FVector& Origin, FTransform& InOutTransform)
	{
		if (!World) return false;
		TArray<ACharacter*> Players;
		for (ULevel* Level : World->GetLevels())
			if (Level)
				for (AActor* Actor : Level->GetActors())
					if (auto* Player = Cast<ASurvivorCharacter>(Actor); Player && !Player->IsSurvivorDead())
						Players.Add(Player);
		if (Players.IsEmpty()) return false;

		ACharacter* Nearest = nullptr;
		float BestSquared = FLT_MAX;
		for (ACharacter* Player : Players)
		{
			const float DistanceSquared = (Player->GetActorLocation() - Origin).SizeSquared();
			if (DistanceSquared < BestSquared) { BestSquared = DistanceSquared; Nearest = Player; }
		}

		constexpr float CapsuleHalfHeight = 0.9f;
		auto IsHiddenFromEveryone = [&](const FVector& Center)
		{
			for (ACharacter* Player : Players)
			{
				const FVector Eye = Player->GetActorLocation() + FVector(0.0f, 0.0f, 0.6f);
				FVector ToSpot = Center - Eye;
				const float Distance = ToSpot.Size();
				if (Distance < 0.01f) return false;
				ToSpot = ToSpot / Distance;
				FVector Forward = Player->GetActorQuat().GetForwardVector();
				Forward.Z = 0.0f;
				FVector FlatToSpot(ToSpot.X, ToSpot.Y, 0.0f);
				// 생존자는 시선대로 몸을 돌린다. 정면 ±70도 밖이면 보이지 않는다
				if (Forward.SizeSquared() > 0.0001f && FlatToSpot.SizeSquared() > 0.0001f &&
					FVector::Dot(Forward.GetSafeNormal(), FlatToSpot.GetSafeNormal()) < 0.35f)
					continue;
				FHitResult Hit;
				FCollisionQueryParams Params(Player);
				if (!World->RaycastSingle(FRay{ Eye, ToSpot }, Hit, Distance - 0.5f, ECollisionChannel::Visibility, Params))
					return false;   // 시야각 안인데 가리는 것도 없다
			}
			return true;
		};

		FNavigationSystem& Navigation = World->GetNavigationSystem();
		std::uniform_real_distribution<float> PickAngle(-PI, PI);
		std::uniform_real_distribution<float> PickDistance(8.0f, 13.0f);
		const FVector PlayerLocation = Nearest->GetActorLocation();
		for (int32 Attempt = 0; Attempt < 24; ++Attempt)
		{
			const float Angle = PickAngle(SpawnRandom);
			const float Radius = PickDistance(SpawnRandom);
			FPathFindingQuery Query;
			Query.Start = PlayerLocation;
			Query.Goal = PlayerLocation + FVector(std::cos(Angle) * Radius, std::sin(Angle) * Radius, 0.0f);
			Query.Selection.bRequiresAgent = true;
			Query.Selection.Agent = FNavAgentProperties{};
			const FPathFindingResult Result = Navigation.FindPath(Query);
			if (Result.Status != ENavPathStatus::Success || !Result.ProjectedStart || !Result.ProjectedGoal) continue;

			const FVector Ground = *Result.ProjectedGoal;
			FVector Flat = Ground - Query.Goal;
			Flat.Z = 0.0f;
			if (Flat.SizeSquared() > 1.5f * 1.5f) continue;                   // 원하는 자리에 바닥이 없다
			if (std::fabs(Ground.Z - Result.ProjectedStart->Z) > 2.5f) continue;   // 다른 층이다
			// 돌진은 직선이다. 길이 크게 돌아가면(벽 너머) 돌진이 벽에 막히므로 거의 곧은 자리만 쓴다
			float PathLength = 0.0f;
			FVector Previous = *Result.ProjectedStart;
			for (const FVector& Corner : Result.Corners) { PathLength += (Corner - Previous).Size(); Previous = Corner; }
			PathLength += (Ground - Previous).Size();
			if (PathLength > Radius * 1.3f) continue;

			const FVector Center = Ground + FVector(0.0f, 0.0f, CapsuleHalfHeight);
			if (!IsHiddenFromEveryone(Center)) continue;
			const FVector ToPlayer = PlayerLocation - Center;
			const float Yaw = std::atan2(ToPlayer.Y, ToPlayer.X) * (180.0f / PI);
			InOutTransform = FTransform(FRotator(0.0f, Yaw, 0.0f), Center);
			return true;
		}
		return false;
	}
	UClass* GetZombieClass(int32 Type)
	{
		switch (Type)
		{
		case 0: return AZombieActor::StaticClass();
		case 1: return ASmokerZombie::StaticClass();
		case 2: return AHunterZombie::StaticClass();
		case 3: return ASpitterZombie::StaticClass();
		case 4: return AChargerZombie::StaticClass();
		case 5: return ATankZombie::StaticClass();
		case 6: return AJockeyZombie::StaticClass();
		default: return nullptr;
		}
	}
}

AEscapeGameMode::AEscapeGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AEscapeGameMode::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld() && GetWorld()->HasAuthority())
		CrowdPresenter = Cast<AZombieCrowdPresenter>(GetWorld()->SpawnActor(AZombieCrowdPresenter::StaticClass()));
	if (GetWorld()) ApplyPlayerSettings(GetWorld()->GetPlayerController());
	// 에디터에서 맵을 직접 실행하면 로비의 BeginIntroTravel이 호출되지 않는다.
	if (UWorld* World = GetWorld(); World && World->HasAuthority() && !World->IsNetServer())
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(World));
			!Instance || !Instance->IsIntroPending())
			if (FindIntroSequenceActor()) StartIntroSequence();
}

UClass* AEscapeGameMode::GetDefaultPawnClass() const
{
	return ASurvivorCharacter::StaticClass();
}

UClass* AEscapeGameMode::GetPlayerControllerClass() const
{
	return ASurvivorPlayerController::StaticClass();
}

UClass* AEscapeGameMode::GetHUDClass() const
{
	return AEscapeHUD::StaticClass();
}

void AEscapeGameMode::RestartPlayer(APlayerController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	ApplyPlayerSettings(NewPlayer);
	if (UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(NewPlayer ? NewPlayer->GetPawn() : nullptr))
			Survivor->SetIntroLocked(Instance->IsIntroPending());
	// 이미 체크포인트에 도달한 상태라면 새로 스폰된 플레이어에도 반영
	if (ActiveCheckpoint)
	{
		if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(NewPlayer ? NewPlayer->GetPawn() : nullptr))
		{
			const UCapsuleComponent* Capsule = Survivor->GetCapsuleComponent();
			const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.88f;
			const FVector Location = ActiveCheckpoint->GetCheckpointRespawnLocation(NextCheckpointRespawnSlot++, HalfHeight);
			const FRotator Rotation(0.0f, ActiveCheckpoint->GetActorRotation().Yaw, 0.0f);
			Survivor->SetRespawnPoint(Location, Rotation);
		}
	}
}

ALevelSequenceActor* AEscapeGameMode::FindIntroSequenceActor() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			ALevelSequenceActor* SequenceActor = Cast<ALevelSequenceActor>(Actor);
			if (!SequenceActor) continue;
			if (!IntroSequenceActorName.empty() && SequenceActor->GetName() == IntroSequenceActorName)
				return SequenceActor;
		}
	}
	return nullptr;
}

void AEscapeGameMode::StartIntroSequence()
{
	if (bIntroStarted || !GetWorld() || !GetWorld()->HasAuthority()) return;
	bIntroStarted = true;
	KRS_LOG(Info, "[Intro] All players arrived. Starting intro sequence from GameMode.");
	if (AGameSession* Session = GetGameSession())
		for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
		{
			const FGameSessionPlayerSlot& Slot = Session->GetSlot(Index);
			if (!Slot.bOccupied) continue;
			if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Slot.Controller ? Slot.Controller->GetPawn() : nullptr))
				Survivor->SetIntroLocked(true);
		}

	const FVector IntroZombies[] = {
		{ 55.0f, 50.0f, 1.5f }, { 58.0f, 53.0f, 1.5f },
		{ 62.0f, 49.0f, 1.5f }, { 65.0f, 56.0f, 1.5f }
	};
	for (const FVector& Position : IntroZombies)
		AcquireZombie(0, FTransform(FRotator(0.0f, 180.0f, 0.0f), Position));

	ActiveIntroSequence = FindIntroSequenceActor();
	if (ActiveIntroSequence)
	{
		if (!ActiveIntroSequence->GetSequencePlayer())
			ActiveIntroSequence->InitializePlayer();
		if (ActiveIntroSequence->GetSequencePlayer())
		{
			ActiveIntroSequence->OnSequenceFinished = [this](ALevelSequenceActor* FinishedActor)
			{
				if (FinishedActor == ActiveIntroSequence)
					FinishIntroSequence();
			};
			ActiveIntroSequence->MulticastPlay();
			return;
		}
	}

	KRS_LOG(Warning, "[Intro] No playable level sequence actor found. Skipping intro.");
	FinishIntroSequence();
}

void AEscapeGameMode::FinishIntroSequence()
{
	if (ActiveIntroSequence)
	{
		ALevelSequenceActor* FinishedActor = ActiveIntroSequence;
		ActiveIntroSequence = nullptr;
		FinishedActor->OnSequenceFinished = nullptr;
		FinishedActor->MulticastStop();
	}
	if (AGameSession* Session = GetGameSession())
	{
		for (int32 Index = 0; Index < AGameSession::MaxPlayers; ++Index)
		{
			const FGameSessionPlayerSlot& Slot = Session->GetSlot(Index);
			if (!Slot.bOccupied) continue;
			if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Slot.Controller ? Slot.Controller->GetPawn() : nullptr))
				Survivor->SetIntroLocked(false);
		}
	}
	if (UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		Instance->FinishIntro();
	KRS_LOG(Info, "[Intro] Sequence finished. Input unlocked.");
}

void AEscapeGameMode::ApplyPlayerSettings(APlayerController* NewPlayer)
{
	if (!NewPlayer) return;
	ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(NewPlayer->GetPawn());
	if (!Survivor) return;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
	{
		const uint32 PlayerId = NewPlayer->GetNetPlayerId();
		const FSurvivorTravelState State = Instance->TakeTravelState(PlayerId);
		const int32 Index = State.bValid ? State.CharacterIndex : Instance->GetCharacterSelection(PlayerId);
		if (Index >= 0) Survivor->SetSurvivorCharacterIndex(Index);
		Survivor->SetPlayerName(Instance->GetPlayerName(PlayerId));
		Survivor->RestoreTravelState(State);
	}
	GameTuningLua::Update();
	Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
}

void AEscapeGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	if (UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		if (Instance->IsIntroPending())
		{
			if (CrowdPresenter) CrowdPresenter->SetZombies(WaveManager.GetZombieData());
			return;
		}
	GameTuningLua::Update();
	const uint32 Version = GameTuningLua::GetVersion();
	if (Version != AppliedTuningVersion)
	{
		AppliedTuningVersion = Version;
		for (ULevel* Level : GetWorld()->GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
			{
				if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Actor))
					Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
				else if (AZombieWaveTrigger* Trigger = Cast<AZombieWaveTrigger>(Actor))
					if (!Trigger->IsActivated()) GameTuningLua::ApplyToWaveTrigger(*Trigger);
			}
		}
	}
	UpdateZombieSpawnPoints();
	TArray<FVector> AlivePlayers;
	for (ULevel* Level : GetWorld()->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (auto* Player = Cast<ASurvivorCharacter>(Actor); Player && !Player->IsSurvivorDead())
					AlivePlayers.Add(Player->GetActorLocation());
	WaveManager.UpdateGoals(AlivePlayers, GetWorld()->GetNavigationSystem(), DeltaTime);
	WaveManager.Tick(DeltaTime, [this](int32 Type, const FVector& Position, const FVector& Direction)
		{
			const float Yaw = std::atan2(Direction.Y, Direction.X) * (180.0f / PI);
			return AcquireZombie(Type, FTransform(FRotator(0.0f, Yaw, 0.0f), Position));
		});
	int32 ActivePooledActors = 0;
	for (ULevel* Level : GetWorld()->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (auto* Zombie = Cast<AZombieActor>(Actor); Zombie && Zombie->IsPooledActive() && !Zombie->IsDead())
					++ActivePooledActors;
	int32 WaveCombatActors = 0;
	for (const FZombieData& Zombie : WaveManager.GetZombieData().GetAll())
		if (Zombie.bAlive && Zombie.CombatActor) ++WaveCombatActors;
	const int32 AvailableWaveSlots = FMath::Max(0, 100 - (ActivePooledActors - WaveCombatActors) -
		WaveManager.GetPendingSpecialCount());
	ZombieLODManager.Tick(DeltaTime, WaveManager.GetZombieData(), WaveManager.GetSplines(),
		AlivePlayers, AvailableWaveSlots, [this](const FZombieData& Zombie)
		{
			const FVector LookDir = Zombie.FacingDirection.SizeSquared() > 0.001f
				? Zombie.FacingDirection : Zombie.Velocity;
			const float Yaw = LookDir.SizeSquared() > 0.001f
				? std::atan2(LookDir.Y, LookDir.X) * (180.0f / PI) : 0.0f;
			const FTransform Transform(FRotator(0.0f, Yaw, 0.0f), Zombie.Position);
			return AcquireZombie(0, Transform,
				CommonZombieAppearance::FromZombieSlot(Zombie.Handle.Index, Zombie.Handle.Generation));
		});
	WaveManager.RefreshHitQuery();
	if (CrowdPresenter) CrowdPresenter->SetZombies(WaveManager.GetZombieData());
	if (WaveManager.GetZombieData().GetAliveCount() > 0)
	{
		WaveSampleTime += DeltaTime;
		WaveMaxFrameTime = FMath::Max(WaveMaxFrameTime, DeltaTime);
		++WaveSampleFrames;
		if (WaveSampleTime >= 5.0f)
		{
			int32 CurrentWaveCombat = 0;
			int32 CrowdCount = 0;
			int32 SplineCount = 0;
			for (const FZombieData& Zombie : WaveManager.GetZombieData().GetAll())
				if (Zombie.bAlive)
				{
					if (Zombie.CombatActor) ++CurrentWaveCombat;
					else if (Zombie.LOD == EZombieLOD::Crowd) ++CrowdCount;
					else ++SplineCount;
				}
			KRS_LOG(Info, "[ZombieWave] alive={} combat={} crowd={} spline={} avg_fps={} worst_frame_ms={}",
				WaveManager.GetZombieData().GetAliveCount(), ActivePooledActors - WaveCombatActors + CurrentWaveCombat,
				CrowdCount, SplineCount,
				WaveSampleFrames / WaveSampleTime, WaveMaxFrameTime * 1000.0f);
			WaveSampleTime = 0.0f;
			WaveMaxFrameTime = 0.0f;
			WaveSampleFrames = 0;
		}
	}
	UpdateSaferoom(DeltaTime);
}

void AEscapeGameMode::UpdateSaferoom(float DeltaTime)
{
	UWorld* World = GetWorld();
	ULevel* Level = World ? World->GetPersistentLevel() : nullptr;
	if (!Level) return;

	// 지역이 끝났으면 통계 화면을 보여 주는 동안 기다렸다가 다음 맵으로 보낸다
	if (EndingSaferoom)
	{
		RoundEndElapsed += DeltaTime;
		if (!bTravelSent && RoundEndElapsed >= EscapeRoundEnd::TravelDelay)
		{
			bTravelSent = true;
			if (EndingSaferoom->NextMapPath.empty())
				KRS_LOG(Warning, "[Saferoom] {} has no NextMapPath", EndingSaferoom->GetName());
			else
				EndingSaferoom->MulticastTravel(EndingSaferoom->NextMapPath);
		}
		return;
	}
	if (AHeliFinaleRadio* Radio = AHeliFinaleRadio::Find(*World);
		Radio && Radio->GetPhase() == EHeliFinalePhase::HeliWaiting)
	{
		if (ASaferoomVolume* Zone = Radio->GetEscapeZone())
		{
			bool bHasSurvivor = false;
			bool bAllInside = true;
			for (ULevel* SearchLevel : World->GetLevels())
				if (SearchLevel)
					for (AActor* Actor : SearchLevel->GetActors())
						if (auto* Survivor = Cast<ASurvivorCharacter>(Actor); Survivor && !Survivor->IsSurvivorDead())
						{
							bHasSurvivor = true;
							if (!Zone->IsInside(Survivor->GetActorLocation())) bAllInside = false;
						}
			if (bHasSurvivor && bAllInside) StartOutroSequence(*Radio);
		}
	}

	TArray<ASaferoomVolume*> EndRooms;
	TArray<ASaferoomVolume*> CheckpointRooms;
	TArray<ASurvivorCharacter*> Survivors;
	TArray<ASurvivorCharacter*> AllSurvivors;
	TArray<ASaferoomDoorActor*> Doors;
	for (AActor* Actor : Level->GetActors())
	{
		if (ASaferoomVolume* Room = Cast<ASaferoomVolume>(Actor))
		{
			if (Room->bEndSaferoom) EndRooms.Add(Room);
			else if (Room->bCheckpointSaferoom && !Room->IsCheckpointActivated()) CheckpointRooms.Add(Room);
		}
		else if (ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(Actor))
		{
			AllSurvivors.Add(Survivor);
			if (Survivor->GetLifeState() != ELifeState::Dead) Survivors.Add(Survivor);
		}
		else if (ASaferoomDoorActor* Door = Cast<ASaferoomDoorActor>(Actor)) Doors.Add(Door);
	}
	if (Survivors.IsEmpty()) return;

	// 살아 있는 생존자 전원이 체크포인트 쉘터에 입장하면 부활 지점 갱신
	for (ASaferoomVolume* Room : CheckpointRooms)
	{
		bool bAllInside = true;
		for (ASurvivorCharacter* Survivor : Survivors)
			if (!Room->IsInside(Survivor->GetActorLocation())) { bAllInside = false; break; }
		if (!bAllInside) continue;

		if (Room->bRequireDoorsClosedForCheckpoint)
		{
			bool bDoorsClosed = true;
			for (ASaferoomDoorActor* Door : Doors)
				if (Room->IsNear(Door->GetActorLocation(), 1.5f) && Door->IsOpen()) { bDoorsClosed = false; break; }
			if (!bDoorsClosed) continue;
		}

		Room->MarkCheckpointActivated();
		ActiveCheckpoint = Room;
		NextCheckpointRespawnSlot = 0;
		const FRotator CheckpointRotation(0.0f, Room->GetActorRotation().Yaw, 0.0f);
		for (ASurvivorCharacter* Survivor : AllSurvivors)
		{
			const UCapsuleComponent* Capsule = Survivor->GetCapsuleComponent();
			const float HalfHeight = Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.88f;
			const FVector RespawnPos = Room->GetCheckpointRespawnLocation(NextCheckpointRespawnSlot++, HalfHeight);
			Survivor->SetRespawnPoint(RespawnPos, CheckpointRotation);
		}
		KRS_LOG(Info, "[Saferoom] Checkpoint activated in {} for {} survivors", Room->GetName(), AllSurvivors.Num());
	}

	for (ASaferoomVolume* Room : EndRooms)
	{
		// L4D처럼 살아 있는 생존자 전원이 안에 있고, 세이프룸 문이 닫혀 있어야 끝난다
		bool bAllInside = true;
		for (ASurvivorCharacter* Survivor : Survivors)
			if (!Room->IsInside(Survivor->GetActorLocation())) { bAllInside = false; break; }
		if (!bAllInside) continue;

		bool bDoorsClosed = true;
		for (ASaferoomDoorActor* Door : Doors)
			if (Room->IsNear(Door->GetActorLocation(), 1.5f) && Door->IsOpen()) { bDoorsClosed = false; break; }
		if (!bDoorsClosed) continue;

		BeginRoundEnd(Room);
		return;
	}
}

void AEscapeGameMode::StartOutroSequence(AHeliFinaleRadio& Radio)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || Radio.GetPhase() != EHeliFinalePhase::HeliWaiting) return;
	ALevelSequenceActor* Outro = nullptr;
	for (ULevel* Level : World->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (auto* Sequence = Cast<ALevelSequenceActor>(Actor);
					Sequence && Sequence->GetName() == AHeliFinaleRadio::OutroActorName)
					Outro = Sequence;
	if (Outro && Outro->LevelSequenceAsset != Radio.EscapeSequence)
		KRS_LOG(Warning, "[Finale] outro actor asset differs from radio setting: {} / {}",
			Outro->LevelSequenceAsset, Radio.EscapeSequence);
	if (Outro && !Outro->GetSequencePlayer() && !Outro->InitializePlayer()) Outro = nullptr;
	Radio.BeginEscape();
	if (Radio.GetPhase() != EHeliFinalePhase::Escaping) return;
	if (Outro) Outro->MulticastPlay();
	else KRS_LOG(Warning, "[Finale] L4DCity2Outro sequence actor is missing or invalid");
}

void AEscapeGameMode::BeginRoundEnd(ASaferoomVolume* Room)
{
	UWorld* World = GetWorld();
	ULevel* Level = World ? World->GetPersistentLevel() : nullptr;
	if (!Room || !Level || !World->HasAuthority() || EndingSaferoom) return;

	KRS_LOG(Info, "[Saferoom] Round ended in {} -> {}", Room->GetName(), Room->NextMapPath);
	for (AActor* Actor : Level->GetActors())
	{
		auto* Survivor = Cast<ASurvivorCharacter>(Actor);
		if (!Survivor) continue;
		// 통계를 보는 동안 움직이거나 쏘지 못하게 한다
		Survivor->SetRoundEndLocked(true);
	}
	Room->SetRoundEnded();
	EndingSaferoom = Room;
	RoundEndElapsed = 0.0f;
}

int32 AEscapeGameMode::SpawnFinaleHorde(const TArray<FVector>& Points, int32 CommonCount, int32 SpecialCount)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || Points.IsEmpty()) return 0;

	TArray<ASurvivorCharacter*> Players;
	for (ULevel* Level : World->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (auto* Player = Cast<ASurvivorCharacter>(Actor); Player && !Player->IsSurvivorDead())
					Players.Add(Player);

	// 무리가 나올 바닥 높이를 찾을 때 생존자·좀비 캡슐은 무시한다
	FCollisionQueryParams Params;
	for (ULevel* Level : World->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (ACharacter* Character = Cast<ACharacter>(Actor))
				{
					Params.AddIgnoredComponent(Character->GetCapsuleComponent());
					Params.AddIgnoredComponent(Character->GetSkeletalMeshComponent());
				}

	std::uniform_int_distribution<int32> PickPoint(0, Points.Num() - 1);
	std::uniform_real_distribution<float> Jitter(-1.5f, 1.5f);
	auto SpawnOne = [&](int32 Type)
	{
		const FVector Base = Points[PickPoint(SpawnRandom)] + FVector(Jitter(SpawnRandom), Jitter(SpawnRandom), 0.0f);
		float GroundZ = Base.Z;
		FHitResult Hit;
		if (World->RaycastSingle(FRay{ Base + FVector(0.0f, 0.0f, 3.0f), FVector(0.0f, 0.0f, -1.0f) }, Hit,
			6.0f, ECollisionChannel::Visibility, Params))
			GroundZ = Hit.ImpactPoint.Z;
		const FVector Location(Base.X, Base.Y, GroundZ + 0.90f);

		ASurvivorCharacter* Nearest = nullptr;
		float BestDistance = FLT_MAX;
		for (ASurvivorCharacter* Player : Players)
		{
			const float Distance = (Player->GetActorLocation() - Location).SizeSquared();
			if (Distance < BestDistance) { BestDistance = Distance; Nearest = Player; }
		}
		float Yaw = 0.0f;
		if (Nearest)
		{
			const FVector To = Nearest->GetActorLocation() - Location;
			Yaw = std::atan2(To.Y, To.X) * (180.0f / PI);
		}
		AZombieActor* Zombie = AcquireZombie(Type, FTransform(FRotator(0.0f, Yaw, 0.0f), Location));
		if (!Zombie) return false;
		// 피날레 무리는 보이지 않아도 생존자를 찾아 달려온다
		Zombie->SetHordeMode(true);
		if (Nearest) Zombie->AlertTo(Nearest);
		return true;
	};

	// 피날레 특수 좀비는 탱크를 빼고 고른다 (스모커·헌터·스피터·차저·자키)
	constexpr int32 FinaleSpecialTypes[] = { 1, 2, 3, 4, 6 };
	std::uniform_int_distribution<int32> PickSpecial(0, static_cast<int32>(std::size(FinaleSpecialTypes)) - 1);
	int32 Specials = 0;
	for (int32 Index = 0; Index < SpecialCount; ++Index)
		if (SpawnOne(FinaleSpecialTypes[PickSpecial(SpawnRandom)])) ++Specials;
	int32 Commons = 0;
	for (int32 Index = 0; Index < CommonCount; ++Index)
		if (SpawnOne(0)) ++Commons;
	KRS_LOG(Info, "[Finale] horde spawned common={} special={}", Commons, Specials);
	return Commons + Specials;
}

AZombieActor* AEscapeGameMode::AcquireZombie(int32 Type, const FTransform& SpawnTransform, int32 Appearance)
{
	if (Type < 0 || Type >= 7) return nullptr;
	int32 ActiveCount = 0;
	for (ULevel* Level : GetWorld()->GetLevels())
		if (Level)
			for (AActor* Actor : Level->GetActors())
				if (auto* Existing = Cast<AZombieActor>(Actor); Existing && Existing->IsPooledActive() && !Existing->IsDead())
					++ActiveCount;
	if (ActiveCount >= 100) return nullptr;
	if (Type == 0 && Appearance < 0)
		Appearance = CommonZombieAppearance::PickRandom();
	// 차저(4)는 어디서 뽑히든 가장 가까운 생존자 근처, 보이지 않는 곳으로 옮겨 나타난다. 자리가 없으면 원래 자리에 둔다
	FTransform FinalTransform = SpawnTransform;
	if (Type == 4) FindHiddenChargerSpawn(GetWorld(), SpawnTransform.Location, FinalTransform);
	auto& Pool = ZombiePools[Type];
	for (AZombieActor* Zombie : Pool)
	{
		if (Zombie && !Zombie->IsPooledActive())
		{
			if (Type == 0) Zombie->SetCommonAppearance(Appearance);
			Zombie->ActivateFromPool(FinalTransform);
			return Zombie;
		}
	}
	if (Pool.Num() >= ZombiePoolCapacity[Type]) return nullptr;
	UWorld* World = GetWorld();
	AZombieActor* Zombie = Cast<AZombieActor>(World->SpawnActorDeferred(GetZombieClass(Type), NAME_None, &FinalTransform));
	if (!Zombie) return nullptr;
	Zombie->SetPoolManaged(true);
	if (Type == 0) Zombie->SetCommonAppearance(Appearance);
	World->FinishSpawningActor(Zombie);
	Pool.Add(Zombie);
	return Zombie;
}

void AEscapeGameMode::UpdateZombieSpawnPoints()
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	TArray<ASurvivorCharacter*> Players;
	TArray<AZombieSpawnPoint*> Points;
	TArray<AZombieWaveWaypoint*> Waypoints;
	TArray<AZombieWaveTrigger*> Triggers;
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			if (auto* Player = Cast<ASurvivorCharacter>(Actor); Player && !Player->IsSurvivorDead()) Players.Add(Player);
			if (auto* Point = Cast<AZombieSpawnPoint>(Actor)) Points.Add(Point);
			if (auto* Waypoint = Cast<AZombieWaveWaypoint>(Actor)) Waypoints.Add(Waypoint);
			if (auto* Trigger = Cast<AZombieWaveTrigger>(Actor)) Triggers.Add(Trigger);
		}
	}
	if (Players.IsEmpty() || Points.IsEmpty()) return;
	for (AZombieSpawnPoint* Point : Points)
	{
		ASurvivorCharacter* NearestPlayer = nullptr;
		float BestDistance = FLT_MAX;
		for (ASurvivorCharacter* Player : Players)
		{
			const float Distance = (Point->GetActorLocation() - Player->GetActorLocation()).SizeSquared();
			if (Distance < BestDistance) { BestDistance = Distance; NearestPlayer = Player; }
		}
		if (Point->WaveId.empty() && NearestPlayer) Point->TryRearm(NearestPlayer->GetActorLocation());
		if (Point->WaveId.empty() && NearestPlayer && Point->TryActivate(NearestPlayer->GetActorLocation()))
			SpawnZombiesAtPoint(*Point);
	}
	for (AZombieWaveTrigger* Trigger : Triggers)
	{
		if (!Trigger || Trigger->IsActivated() || Trigger->WaveId.empty()) continue;
		TArray<AZombieSpawnPoint*> WavePoints;
		for (AZombieSpawnPoint* Point : Points)
			if (Point && Point->WaveId == Trigger->WaveId) WavePoints.Add(Point);
		if (WavePoints.IsEmpty()) continue;
		for (ASurvivorCharacter* Player : Players)
		{
			if (Trigger->IsPlayerInside(Player->GetActorLocation()) &&
				WaveManager.StartWave(*Trigger, WavePoints, Waypoints,
					Trigger->GetActorLocation(), World->GetNavigationSystem()))
			{
				Trigger->MarkActivated();
				break;
			}
		}
	}
}

void AEscapeGameMode::SpawnZombiesAtPoint(AZombieSpawnPoint& Point)
{
	if (!Point.CanSpawn()) return;
	const FVector Extent = Point.GetSpawnExtent();
	std::uniform_real_distribution<float> X(-Extent.X, Extent.X);
	std::uniform_real_distribution<float> Y(-Extent.Y, Extent.Y);
	std::uniform_real_distribution<float> Yaw(-180.0f, 180.0f);
	auto Transform = [&]() { return Point.MakeSpawnTransform(X(SpawnRandom), Y(SpawnRandom), Yaw(SpawnRandom)); };
	while (Point.CanSpawn() && Point.GetRemainingSpecialCount() > 0)
	{
		const bool bFixedType = Point.SpecialType >= 1 && Point.SpecialType <= SpecialZombieTypeCount;
		const int32 FirstType = bFixedType ? Point.SpecialType : std::uniform_int_distribution<int32>(1, SpecialZombieTypeCount)(SpawnRandom);
		bool bSpawned = false;
		for (int32 Offset = 0; Offset < (bFixedType ? 1 : SpecialZombieTypeCount); ++Offset)
		{
			const int32 Type = 1 + (FirstType - 1 + Offset) % SpecialZombieTypeCount;
			if (AZombieActor* Special = AcquireZombie(Type, Transform()))
			{
				KRS_LOG(Info, "[ZombieSpawn] {} special type {}", Point.GetName(), Type);
				Point.RecordSpawn(true, Special);
				bSpawned = true;
				break;
			}
		}
		if (!bSpawned) return;
	}
	while (Point.CanSpawn())
	{
		AZombieActor* Common = AcquireZombie(0, Transform());
		if (!Common) return;
		Point.RecordSpawn(false, Common);
	}
}

void AEscapeGameMode::Logout(APlayerController* Exiting)
{
	if (Exiting)
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
		{
			Instance->ClearCharacterSelection(Exiting->GetNetPlayerId());
			Instance->RemoveIntroPlayer(Exiting->GetNetPlayerId());
		}
	if (ASurvivorCharacter* Leaving = Exiting ? Cast<ASurvivorCharacter>(Exiting->GetPawn()) : nullptr)
	{
		Leaving->GetInteraction()->Cancel();
		for (ULevel* Level : GetWorld()->GetLevels())
		{
			for (AActor* Actor : Level->GetActors())
			{
				if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
					Survivor->GetInteraction()->CancelForTarget(Leaving);
			}
		}
	}
	Super::Logout(Exiting);
}
