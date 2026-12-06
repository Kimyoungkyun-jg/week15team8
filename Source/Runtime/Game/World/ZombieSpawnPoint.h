#pragma once

#include "GameFramework/Actor.h"
#include "ZombieSpawnPoint.generated.h"

class UBoxComponent;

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
	void RecordSpawn(bool bSpecial);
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
	UPROPERTY(EditAnywhere)
	FString RouteId;
	UPROPERTY(EditAnywhere)
	bool bDropFromRoof = false;
	UPROPERTY(EditAnywhere)
	FVector DropLandingOffset = FVector::ZeroVector;
private:
	UBoxComponent* Box = nullptr;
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
