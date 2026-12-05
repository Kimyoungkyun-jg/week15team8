#pragma once

#include "GameFramework/Actor.h"
#include "ZombieSpawnPoint.generated.h"

class UBoxComponent;

// 게임 모드가 주기적으로 선택하는 좀비 스폰 영역.
UCLASS()
class AZombieSpawnPoint : public AActor
{
	GENERATED_BODY()
public:
	AZombieSpawnPoint();
	FTransform MakeSpawnTransform(float OffsetX, float OffsetY, float Yaw) const;
	FVector GetSpawnExtent() const;
private:
	UBoxComponent* Box = nullptr;
};
