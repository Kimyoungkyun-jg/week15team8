#pragma once

#include "GameFramework/GameMode.h"
#include "Containers/Array.h"
#include "Math/Transform.h"
#include "Game/ZombieWaveManager.h"
#include "EscapeGameMode.generated.h"

// 탈출 게임 모드. 씬의 GameModeClassName을 "AEscapeGameMode"로 두면
// 생존자(ASurvivorCharacter)와 생존자 컨트롤러(ASurvivorPlayerController)로 시작한다.
// TODO 세이프하우스, 탈출 판정 (사망 후 부활은 ASurvivorCharacter가 직접 한다)
UCLASS()
class AEscapeGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AEscapeGameMode();
	void BeginPlay() override;
	virtual UClass* GetDefaultPawnClass() const override;
	virtual UClass* GetPlayerControllerClass() const override;
	virtual UClass* GetHUDClass() const override;
	void RestartPlayer(APlayerController* NewPlayer) override;
	void Tick(float DeltaTime) override;
	virtual void Logout(APlayerController* Exiting) override;

private:
	void ApplyPlayerSettings(APlayerController* Player);
	void UpdateZombieSpawnPoints();
	void SpawnZombiesAtPoint(class AZombieSpawnPoint& Point);
	class AZombieActor* SpawnWaveZombie(class AZombieSpawnPoint& Point);
	class AZombieActor* AcquireZombie(int32 Type, const FTransform& SpawnTransform);
	TArray<class AZombieActor*> ZombiePools[6];
	FZombieWaveManager WaveManager;
	uint32 AppliedTuningVersion = 0;
};
