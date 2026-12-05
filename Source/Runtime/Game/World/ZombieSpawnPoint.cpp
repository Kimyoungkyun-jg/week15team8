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
#include <cmath>

AZombieSpawnPoint::AZombieSpawnPoint()
{
	Box = CreateDefaultSubobject<UBoxComponent>("Box");
	SetRootComponent(Box);
	Box->BoxExtent = FVector(4.0f, 4.0f, 2.0f);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->bGenerateOverlapEvents = false;
}

FVector AZombieSpawnPoint::GetSpawnExtent() const
{
	return Box ? Box->GetScaledBoxExtent() : FVector::ZeroVector;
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
