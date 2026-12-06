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
	void BeginPlay() override;
	bool IsPlayerInside(const FVector& PlayerLocation) const;
	void SetTriggerRadius(float InRadius);
	float GetTriggerRadius() const;
	void RequestActivation();
	void MarkActivated();
	bool IsActivated() const { return bActivated; }
	bool HasSpecialSpawns() const
	{
		return SmokerCount > 0 || HunterCount > 0 || SpitterCount > 0 ||
			ChargerCount > 0 || TankCount > 0 || JockeyCount > 0;
	}

	UPROPERTY(EditAnywhere)
	FString WaveId;
	UPROPERTY(EditAnywhere)
	bool bRequireExplicitActivation = false;
	// 일반 좀비 수. 특수 좀비는 아래 종류별 수량만큼 추가로 생성한다.
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 TotalZombies = 5000;
	UPROPERTY(EditAnywhere)
	float SpawnPerSecond = 100.0f;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 SmokerCount = 0;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 HunterCount = 0;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 SpitterCount = 0;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 ChargerCount = 0;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 TankCount = 0;
	UPROPERTY(EditAnywhere, meta=(ClampMin=0))
	int32 JockeyCount = 0;

private:
	USphereComponent* TriggerSphere = nullptr;
	bool bActivationRequested = false;
	bool bActivated = false;
};
