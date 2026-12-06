#pragma once

#include "GameFramework/Actor.h"
#include "ZombieWaveTrigger.generated.h"

class USphereComponent;

// 생존자가 영역에 들어오면 같은 WaveId의 스폰 지점에서 웨이브를 한 번 시작한다.
UCLASS()
class AZombieWaveTrigger : public AActor
{
	GENERATED_BODY()
public:
	AZombieWaveTrigger();
	bool IsPlayerInside(const FVector& PlayerLocation) const;
	void MarkActivated();
	bool IsActivated() const { return bActivated; }

	UPROPERTY(EditAnywhere)
	FString WaveId;
	UPROPERTY(EditAnywhere)
	int32 TotalZombies = 5000;
	UPROPERTY(EditAnywhere)
	float SpawnPerSecond = 100.0f;

private:
	USphereComponent* TriggerSphere = nullptr;
	bool bActivated = false;
};
