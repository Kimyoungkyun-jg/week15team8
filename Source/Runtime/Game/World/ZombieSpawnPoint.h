#pragma once

#include "GameFramework/Actor.h"
#include "ZombieSpawnPoint.generated.h"

class UBoxComponent;
class AZombieActor;

// 생존자가 접근하면 한 번 활성화되어 생성 한도까지 좀비를 배치하는 영역.
UCLASS()
class AZombieSpawnPoint : public AActor
{
	GENERATED_BODY()
public:
	AZombieSpawnPoint();
	FTransform MakeSpawnTransform(float OffsetX, float OffsetY, float Yaw) const;
	FVector GetSpawnExtent() const;
	FVector GetDropStartLocation() const;
	FVector GetDropLandingLocation() const { return GetActorLocation() + DropLandingOffset; }
	bool TryActivate(const FVector& PlayerLocation);
	bool CanSpawn() const { return bActivated && !bCleared; }
	void RecordSpawn(bool bSpecial, AZombieActor* Zombie = nullptr);
	// bRearmWhenClear일 때: 낸 좀비가 모두 죽었고 플레이어가 반경 밖이면 다시 쓸 수 있게 되돌린다
	void TryRearm(const FVector& NearestPlayerLocation);
	int32 GetRemainingSpawnCount() const { return FMath::Max(0, MaxSpawnCount - SpawnedCount); }
	int32 GetRemainingSpecialCount() const { return FMath::Max(0, FMath::Min(SpecialSpawnCount, MaxSpawnCount) - SpecialSpawnedCount); }

	UPROPERTY(EditAnywhere)
	float ActivationRadius = 18.0f;
	UPROPERTY(EditAnywhere)
	int32 MaxSpawnCount = 14;
	UPROPERTY(EditAnywhere)
	int32 SpecialSpawnCount = 4;
	// 비어 있으면 기존 접근형 스폰 지점으로 동작한다.
	UPROPERTY(EditAnywhere)
	FString WaveId;
	// 0이면 특수 좀비 종류를 무작위로 고른다. 1 Smoker, 2 Hunter, 3 Spitter, 4 Charger, 5 Tank, 6 Jockey로 고정
	UPROPERTY(EditAnywhere)
	int32 SpecialType = 0;
	// 테스트용: 다 죽이고 반경 밖으로 나갔다 오면 다시 스폰한다
	UPROPERTY(EditAnywhere)
	bool bRearmWhenClear = false;
	UPROPERTY(EditAnywhere)
	FString RouteId;
	UPROPERTY(EditAnywhere)
	bool bDropFromRoof = false;
	UPROPERTY(EditAnywhere)
	FVector DropLandingOffset = FVector::ZeroVector;
private:
	UBoxComponent* Box = nullptr;
	TArray<AZombieActor*> SpawnedZombies;
	int32 SpawnedCount = 0;
	int32 SpecialSpawnedCount = 0;
	bool bActivated = false;
	bool bCleared = false;
};

// 같은 RouteId의 스폰 지점이 순서대로 지나는 편집 가능한 경유점.
UCLASS()
class AZombieWaveWaypoint : public AActor
{
	GENERATED_BODY()
public:
	AZombieWaveWaypoint();
	UPROPERTY(EditAnywhere)
	FString RouteId;
	UPROPERTY(EditAnywhere)
	int32 Order = 0;
};
