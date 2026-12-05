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
#include "GameFramework/Actor/ZombieActor.h"
#include "GameFramework/Actor/SmokerZombie.h"
#include "GameFramework/Actor/HunterZombie.h"
#include "GameFramework/Actor/SpitterZombie.h"
#include "GameFramework/Actor/ChargerZombie.h"
#include "GameFramework/Actor/TankZombie.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include <limits>
#include <random>

namespace
{
	constexpr int32 ZombiePoolCapacity[] = { 200, 10, 10, 10, 10, 10 };
	std::mt19937 SpawnRandom(std::random_device{}());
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
	if (GetWorld()) ApplyPlayerSettings(GetWorld()->GetPlayerController());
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
}

void AEscapeGameMode::ApplyPlayerSettings(APlayerController* NewPlayer)
{
	if (!NewPlayer) return;
	ASurvivorCharacter* Survivor = Cast<ASurvivorCharacter>(NewPlayer->GetPawn());
	if (!Survivor) return;
	if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
	{
		const int32 Index = Instance->GetCharacterSelection(NewPlayer->GetNetPlayerId());
		if (Index >= 0) Survivor->SetSurvivorCharacterIndex(Index);
	}
	GameTuningLua::Update();
	Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
}

void AEscapeGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	GameTuningLua::Update();
	const uint32 Version = GameTuningLua::GetVersion();
	if (Version != AppliedTuningVersion)
	{
		AppliedTuningVersion = Version;
		for (ULevel* Level : GetWorld()->GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
				if (auto* Survivor = Cast<ASurvivorCharacter>(Actor))
					Survivor->SetBaseMoveSpeeds(GameTuning::MoveSpeed, GameTuning::CrouchMoveSpeed);
		}
	}
	ZombieSpawnTimer -= DeltaTime;
	if (ZombieSpawnTimer <= 0.0f)
	{
		SpawnZombieWave();
		ZombieSpawnTimer = FMath::Max(1.0f, ZombieSpawnInterval);
	}
}

AZombieActor* AEscapeGameMode::AcquireZombie(int32 Type, const FTransform& SpawnTransform)
{
	if (Type < 0 || Type >= 6) return nullptr;
	auto& Pool = ZombiePools[Type];
	for (AZombieActor* Zombie : Pool)
	{
		if (Zombie && !Zombie->IsPooledActive())
		{
			Zombie->ActivateFromPool(SpawnTransform);
			return Zombie;
		}
	}
	if (Pool.Num() >= ZombiePoolCapacity[Type]) return nullptr;
	UWorld* World = GetWorld();
	AZombieActor* Zombie = Cast<AZombieActor>(World->SpawnActorDeferred(GetZombieClass(Type), NAME_None, &SpawnTransform));
	if (!Zombie) return nullptr;
	Zombie->SetPoolManaged(true);
	World->FinishSpawningActor(Zombie);
	Pool.Add(Zombie);
	return Zombie;
}

void AEscapeGameMode::SpawnZombieWave()
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	TArray<ASurvivorCharacter*> Players;
	AZombieSpawnPoint* Nearest = nullptr;
	TArray<AZombieSpawnPoint*> Points;
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			if (auto* Player = Cast<ASurvivorCharacter>(Actor); Player && !Player->IsSurvivorDead()) Players.Add(Player);
			if (auto* Point = Cast<AZombieSpawnPoint>(Actor)) Points.Add(Point);
		}
	}
	if (Players.IsEmpty() || Points.IsEmpty()) return;
	ASurvivorCharacter* Player = Players[NextSpawnPlayerIndex++ % Players.Num()];
	float BestDistance = std::numeric_limits<float>::max();
	for (AZombieSpawnPoint* Point : Points)
	{
		const float Distance = (Point->GetActorLocation() - Player->GetActorLocation()).SizeSquared();
		if (Distance < BestDistance) { BestDistance = Distance; Nearest = Point; }
	}
	const FVector Extent = Nearest->GetSpawnExtent();
	std::uniform_real_distribution<float> X(-Extent.X, Extent.X);
	std::uniform_real_distribution<float> Y(-Extent.Y, Extent.Y);
	std::uniform_real_distribution<float> Yaw(-180.0f, 180.0f);
	auto Transform = [&]() { return Nearest->MakeSpawnTransform(X(SpawnRandom), Y(SpawnRandom), Yaw(SpawnRandom)); };
	for (int32 Index = 0; Index < FMath::Max(0, CommonZombiesPerWave); ++Index)
		AcquireZombie(0, Transform());
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const int32 FirstType = std::uniform_int_distribution<int32>(1, 5)(SpawnRandom);
		for (int32 Offset = 0; Offset < 5; ++Offset)
			if (AcquireZombie(1 + (FirstType - 1 + Offset) % 5, Transform())) break;
	}
}

void AEscapeGameMode::Logout(APlayerController* Exiting)
{
	if (Exiting)
		if (auto* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
			Instance->ClearCharacterSelection(Exiting->GetNetPlayerId());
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
