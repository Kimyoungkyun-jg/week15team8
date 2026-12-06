#pragma once

#include "GameFramework/GameMode.h"
#include "Containers/Array.h"
#include "Math/Transform.h"
#include "Game/ZombieWaveManager.h"
#include "Game/ZombieLODManager.h"
#include "EscapeGameMode.generated.h"

// 탈출 게임 모드. 씬의 GameModeClassName을 "AEscapeGameMode"로 두면
// 생존자(ASurvivorCharacter)와 생존자 컨트롤러(ASurvivorPlayerController)로 시작한다.
// 끝 세이프룸(ASaferoomVolume)에 생존자가 모두 들어오고 문이 닫히면 통계 화면 → 다음 맵으로 이동한다.
// (사망 후 부활은 ASurvivorCharacter가 직접 한다)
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
	FZombieWaveManager& GetWaveManager() { return WaveManager; }
	const FZombieWaveManager& GetWaveManager() const { return WaveManager; }
	virtual void Logout(APlayerController* Exiting) override;
	// 게임 인스턴스가 전원 도착을 확인하면 호출해 인트로 시퀀스를 시작한다
	void StartIntroSequence();

	// 피날레 좀비 무리: Points 근처(바닥)에서 일반 CommonCount, 특수 SpecialCount를 내고
	// 가장 가까운 생존자에게 바로 달려들게 한다. 실제로 낸 수를 돌려준다
	int32 SpawnFinaleHorde(const TArray<FVector>& Points, int32 CommonCount, int32 SpecialCount);
	// 지역 끝: 생존자를 멈추고 Room으로 모든 화면에 통계를 띄운 뒤 Room->NextMapPath로 보낸다
	void BeginRoundEnd(class ASaferoomVolume* Room);
	bool IsRoundEnding() const { return EndingSaferoom != nullptr; }
	// 맵을 옮기기 직전에 생존자별 증강·체력·인벤토리를 GameInstance에 저장한다 (개발자 모드 맵 이동도 쓴다)
	// 맵을 옮기기 직전에 생존자별 증강·체력·인벤토리를 GameInstance에 저장한다
	void SaveSurvivorsForTravel();

private:
	void ApplyPlayerSettings(APlayerController* Player);
	void FinishIntroSequence();
	class ALevelSequenceActor* FindIntroSequenceActor() const;
	void UpdateZombieSpawnPoints();
	// 끝 세이프룸 도착 판정과 다음 맵 이동 (UE: AGameMode::EndMatch → ServerTravel)
	void UpdateSaferoom(float DeltaTime);
	void StartOutroSequence(class AHeliFinaleRadio& Radio);
	void SpawnZombiesAtPoint(class AZombieSpawnPoint& Point);
	class AZombieActor* AcquireZombie(int32 Type, const FTransform& SpawnTransform, int32 Appearance = -1);
	TArray<class AZombieActor*> ZombiePools[7];
	class AZombieCrowdPresenter* CrowdPresenter = nullptr;
	FZombieWaveManager WaveManager;
	FZombieLODManager ZombieLODManager;
	float WaveSampleTime = 0.0f;
	float WaveMaxFrameTime = 0.0f;
	int32 WaveSampleFrames = 0;
	uint32 AppliedTuningVersion = 0;
	class ASaferoomVolume* EndingSaferoom = nullptr;   // 레벨이 소유한다. 지역이 끝난 세이프룸
	float RoundEndElapsed = 0.0f;
	bool bTravelSent = false;
	bool bIntroStarted = false;
	FString IntroSequenceActorName = "L4DCityIntro";
	class ALevelSequenceActor* ActiveIntroSequence = nullptr;
};
