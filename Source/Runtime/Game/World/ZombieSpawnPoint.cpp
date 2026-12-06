#include "EnginePCH.h"
#include "Game/World/ZombieSpawnPoint.h"
#include "Collision/CollisionQueryParams.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Actor/ZombieActor.h"
#include <algorithm>
#include <cmath>

AZombieSpawnPoint::AZombieSpawnPoint()
{
	Box = CreateDefaultSubobject<UBoxComponent>("Box");
	SetRootComponent(Box);
	Box->BoxExtent = FVector(4.0f, 4.0f, 2.0f);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->bGenerateOverlapEvents = false;
}

AZombieWaveWaypoint::AZombieWaveWaypoint()
{
	UBoxComponent* Marker = CreateDefaultSubobject<UBoxComponent>("Marker");
	SetRootComponent(Marker);
	Marker->BoxExtent = FVector(0.35f, 0.35f, 0.8f);
	Marker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Marker->bGenerateOverlapEvents = false;
}

bool AZombieSpawnPoint::TryActivate(const FVector& PlayerLocation)
{
	if (bCleared || MaxSpawnCount <= 0 || ActivationRadius <= 0.0f) return false;
	if (!bActivated && (PlayerLocation - GetActorLocation()).SizeSquared() <= ActivationRadius * ActivationRadius)
	{
		bActivated = true;
		KRS_LOG(Info, "[ZombieSpawn] {} activated (max {}, special {})", GetName(), MaxSpawnCount, SpecialSpawnCount);
	}
	return bActivated;
}

void AZombieSpawnPoint::RecordSpawn(bool bSpecial, AZombieActor* Zombie)
{
	if (!CanSpawn()) return;
	if (Zombie) SpawnedZombies.Add(Zombie);
	++SpawnedCount;
	if (bSpecial) ++SpecialSpawnedCount;
	if (SpawnedCount >= MaxSpawnCount)
	{
		bCleared = true;
		KRS_LOG(Info, "[ZombieSpawn] {} cleared after {} spawns", GetName(), SpawnedCount);
	}
}

void AZombieSpawnPoint::TryRearm(const FVector& NearestPlayerLocation)
{
	if (!bRearmWhenClear || !bCleared) return;
	if ((NearestPlayerLocation - GetActorLocation()).SizeSquared() <= ActivationRadius * ActivationRadius) return;
	for (AZombieActor* Zombie : SpawnedZombies)
		if (Zombie && Zombie->IsPooledActive() && !Zombie->IsDead()) return;
	SpawnedZombies.Empty();
	SpawnedCount = 0;
	SpecialSpawnedCount = 0;
	bActivated = false;
	bCleared = false;
	KRS_LOG(Info, "[ZombieSpawn] {} rearmed", GetName());
}

FVector AZombieSpawnPoint::GetSpawnExtent() const
{
	return Box ? Box->GetScaledBoxExtent() : FVector::ZeroVector;
}

FVector AZombieSpawnPoint::GetDropStartLocation() const
{
	FVector Start = MakeSpawnTransform(0.0f, 0.0f, 0.0f).Location;
	const FVector TowardLanding(DropLandingOffset.X, DropLandingOffset.Y, 0.0f);
	const FVector Extent = GetSpawnExtent();
	const float Approach = std::max(0.0f, std::max(Extent.X, Extent.Y) - 0.5f);
	Start += TowardLanding.GetSafeNormal() * std::min(Approach, TowardLanding.Length());
	return Start;
}

FTransform AZombieSpawnPoint::MakeSpawnTransform(float OffsetX, float OffsetY, float Yaw) const
{
	const FVector Center = GetActorLocation();
	const FVector Extent = GetSpawnExtent();
	const float Radians = FMath::DegreesToRadians(GetActorRotation().Yaw);
	const FVector Offset(OffsetX * std::cos(Radians) - OffsetY * std::sin(Radians),
		OffsetX * std::sin(Radians) + OffsetY * std::cos(Radians), 0.0f);
	const FVector Top = Center + Offset + FVector(0.0f, 0.0f, Extent.Z);
	float GroundZ = Center.Z - Extent.Z;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(this);
		for (ULevel* Level : World->GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
			{
				if (ACharacter* Character = Cast<ACharacter>(Actor))
				{
					Params.AddIgnoredComponent(Character->GetCapsuleComponent());
					Params.AddIgnoredComponent(Character->GetSkeletalMeshComponent());
				}
			}
		}
		if (World->RaycastSingle(FRay{ Top, FVector(0.0f, 0.0f, -1.0f) }, Hit,
			Extent.Z * 2.0f, ECollisionChannel::Visibility, Params))
			GroundZ = Hit.ImpactPoint.Z;
	}
	return FTransform(FRotator(0.0f, Yaw, 0.0f), FVector(Top.X, Top.Y, GroundZ + 0.90f));
}
