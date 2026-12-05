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
private:
	UBoxComponent* Box = nullptr;
	int32 SpawnedCount = 0;
	int32 SpecialSpawnedCount = 0;
	bool bActivated = false;
	bool bCleared = false;
};
