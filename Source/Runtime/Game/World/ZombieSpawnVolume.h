#pragma once

#include "GameFramework/Actor.h"
#include "ZombieSpawnVolume.generated.h"

class UBoxComponent;

// 좀비 스폰 영역. 게임이 시작(BeginPlay)되면 박스 안에 좀비 ZombieCount마리를 바로 세운다.
//   영역 크기: Box 컴포넌트의 BoxExtent(반 크기, m) × 액터 스케일. 에디터에서 상자 선으로 보인다
//   위치: 박스 안 무작위 XY. 서로 MinSpacing보다 가깝지 않게 고르고, 박스 윗면에서 아래로 쏴서 바닥에 세운다
//   박스 안에 바닥이 없으면 박스 아랫면 높이에 세운다
UCLASS()
class AZombieSpawnVolume : public AActor
{
	GENERATED_BODY()

public:
	AZombieSpawnVolume();
	virtual void BeginPlay() override;

	UPROPERTY(EditAnywhere)
	int32 ZombieCount = 10;

	// 좀비끼리 최소 간격 (m). 영역이 좁아 자리가 없으면 간격을 무시하고 세운다
	UPROPERTY(EditAnywhere)
	float MinSpacing = 0.8f;

private:
	UBoxComponent* Box = nullptr;
};
