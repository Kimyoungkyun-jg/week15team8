#include "EnginePCH.h"
#include "Game/World/ZombieSpawnVolume.h"
#include "Game/EscapeGameMode.h"
#include "Game/GameTuningLua.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Collision/CollisionQueryParams.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include <algorithm>
#include <random>

namespace
{
	constexpr int32 MaxTriesPerZombie = 30;   // 간격을 지키는 자리를 이만큼 찾아보고, 없으면 간격을 무시한다
	constexpr float GroundGap = 0.05f;        // 바닥에서 살짝 띄워 세운다 (m)
	constexpr float CrowdCapsuleHalfHeight = 0.85f;
}

AZombieSpawnVolume::AZombieSpawnVolume()
{
	Box = CreateDefaultSubobject<UBoxComponent>("Box");
	SetRootComponent(Box);
	Box->BoxExtent = FVector(5.0f, 5.0f, 2.0f);
	// 영역 표시용일 뿐이다: 아무것과도 부딪히거나 겹치지 않는다
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->bGenerateOverlapEvents = false;
}

void AZombieSpawnVolume::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !World->HasAuthority()) return;
	GameTuningLua::Update();
	GameTuningLua::ApplyToSpawnVolume(*this);
	if (ZombieCount <= 0) return;

	const FVector Center = Box->GetWorldLocation();
	const FVector Extent = Box->GetScaledBoxExtent();
	const float Yaw = GetActorRotation().Yaw;
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const float CosYaw = std::cos(YawRad);
	const float SinYaw = std::sin(YawRad);

	std::mt19937 Rng(std::random_device{}());
	std::uniform_real_distribution<float> RandX(-Extent.X, Extent.X);
	std::uniform_real_distribution<float> RandY(-Extent.Y, Extent.Y);
	std::uniform_real_distribution<float> RandYaw(-180.0f, 180.0f);

	TArray<FVector> Placed;
	const float MinSpacingSquared = MinSpacing * MinSpacing;
	FCollisionQueryParams Params(this);
	AEscapeGameMode* EscapeMode = Cast<AEscapeGameMode>(World->GetGameMode());
	int32 Spawned = 0;

	for (int32 i = 0; i < ZombieCount; ++i)
	{
		// 1. 간격을 지키는 XY 자리를 고른다 (박스 회전은 Yaw만 반영)
		FVector Local;
		for (int32 Try = 0; Try < MaxTriesPerZombie; ++Try)
		{
			Local = FVector(RandX(Rng), RandY(Rng), 0.0f);
			const bool bTooClose = std::any_of(Placed.begin(), Placed.end(),
				[&](const FVector& P) { return (P - Local).SizeSquared() < MinSpacingSquared; });
			if (!bTooClose) break;
		}
		Placed.Add(Local);
		const FVector Offset(Local.X * CosYaw - Local.Y * SinYaw, Local.X * SinYaw + Local.Y * CosYaw, 0.0f);

		// 2. 박스 윗면에서 아래로 쏴서 바닥을 찾는다
		const FVector Top = Center + Offset + FVector(0.0f, 0.0f, Extent.Z);
		float GroundZ = Center.Z - Extent.Z;
		FHitResult Hit;
		const FRay Ray{ Top, FVector(0.0f, 0.0f, -1.0f) };
		if (World->RaycastSingle(Ray, Hit, Extent.Z * 2.0f, ECollisionChannel::Visibility, Params))
			GroundZ = Hit.ImpactPoint.Z;

		// 탈출 모드에서는 대기 군중으로 등록해 근접 시에만 전투 액터로 승격
		if (EscapeMode)
		{
			const FVector Location(Top.X, Top.Y, GroundZ + CrowdCapsuleHalfHeight + GroundGap);
			if (EscapeMode->GetWaveManager().SpawnAmbientZombie(Location, RandYaw(Rng)))
			{
				++Spawned;
			}
			continue;
		}

		// 3. 캡슐 절반 높이만큼 올려 세운다
		AZombieActor* Zombie = Cast<AZombieActor>(World->SpawnActorDeferred(AZombieActor::StaticClass()));
		if (!Zombie) continue;
		const float HalfHeight = Zombie->GetCapsuleComponent()->CapsuleHalfHeight;
		const FVector Location(Top.X, Top.Y, GroundZ + HalfHeight + GroundGap);
		Zombie->GetRootComponent()->SetTransform(FTransform(FRotator(0.0f, RandYaw(Rng), 0.0f), Location));
		World->FinishSpawningActor(Zombie);
		// 다음 좀비의 바닥 찾기 레이가 방금 세운 좀비에 걸리지 않게 한다
		Params.AddIgnoredComponent(Zombie->GetCapsuleComponent());
		Params.AddIgnoredComponent(Zombie->GetSkeletalMeshComponent());
		++Spawned;
	}
	KRS_LOG(Info, "[ZombieSpawnVolume] {} spawned {}/{} zombies", GetName(), Spawned, ZombieCount);
}
