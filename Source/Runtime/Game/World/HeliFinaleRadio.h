#pragma once

#include "Game/World/InteractableActor.h"
#include "HeliFinaleRadio.generated.h"

class UAudioComponent;
class UStaticMeshComponent;
class ASaferoomVolume;
class ULevelSequence;
class ULevelSequencePlayer;

namespace EHeliFinalePhase
{
	enum Type : int32
	{
		Idle = 0,         // 무전 전
		Holdout = 1,      // 버티는 중 (좀비 무리)
		HeliArriving = 2, // 헬기가 날아오는 중
		HeliWaiting = 3,  // 헬기 도착, 탈출 영역에 모이길 기다림
		Escaping = 4,     // 탈출 컷씬
		Credits = 5,      // 검은 화면 크레딧
		Finished = 6,     // 통계 화면 → 로비
	};
}

// 헬기 구조 피날레의 무전기 (L4D 피날레 무전기).
//   1. 살아 있는 생존자가 모두 광장(PlazaCenter ± PlazaExtent) 안에 있으면 무전기를 쓸 수 있다
//   2. 무전 후 HoldoutDuration 동안 HordeInterval마다 FinaleHordeSpawn* 지점에서 좀비 무리가 나온다
//   3. 시간이 다 되면 헬기(HeliActorName)가 ArriveSequence로 날아와 광장 위에 뜬다
//   4. GameMode가 살아 있는 생존자 전원의 탈출 영역 진입을 확인하고 EscapeSequence 컷씬을 멀티캐스트한다
//   5. 컷씬이 끝나면 탈출 영역 볼륨으로 통계 화면을 띄우고 NextMapPath(로비)로 이동한다
// 서버가 단계를 정해 복제하고, 헬기 도착·생존자 숨김은 각 머신이 단계를 보고 처리한다.
UCLASS()
class AHeliFinaleRadio : public AInteractableActor
{
	GENERATED_BODY()

public:
	AHeliFinaleRadio();
	~AHeliFinaleRadio() override;

	void BeginPlay() override;
	void Tick(float DeltaTime) override;
	void EndPlay() override;
	void InitializeReplicatedPresentation() override;
	void TickReplicatedPresentation(float DeltaTime) override;

	bool CanInteract(const ASurvivorCharacter& User) const override;
	bool GetInteraction(ASurvivorCharacter* User, FInteraction& OutInteraction) override;

	int32 GetPhase() const { return Phase; }
	ASaferoomVolume* GetEscapeZone() const { return FindEscapeZone(); }
	void BeginEscape();
	void PlayEndingMusic();
	// 컷씬 중이면 HUD를 숨긴다
	bool IsCinematic() const { return Phase >= EHeliFinalePhase::Escaping; }
	// 화면 위쪽 목표 문구 (없으면 빈 문자열)
	FString GetObjectiveText(const ASurvivorCharacter* LocalSurvivor) const;

	static AHeliFinaleRadio* Find(const UWorld& World);
	static constexpr const char* OutroActorName = "L4DCity2Outro";

	// 광장 (모여야 무전기를 쓸 수 있다). 박스 중심과 반 크기 (m)
	UPROPERTY(EditAnywhere)
	FVector PlazaCenter = FVector(77.5f, 73.0f, 1.5f);
	UPROPERTY(EditAnywhere)
	FVector PlazaExtent = FVector(27.0f, 23.5f, 4.0f);

	// 무전기에서 이 거리(m) 안이어야 쓸 수 있다
	UPROPERTY(EditAnywhere)
	float UseRange = 2.5f;

	// 무전 후 헬기가 오기까지 (초)
	UPROPERTY(EditAnywhere)
	float HoldoutDuration = 90.0f;
	// 좀비 무리 간격 (초)
	UPROPERTY(EditAnywhere)
	float HordeInterval = 10.0f;
	// 무리 한 번의 일반 좀비 수
	UPROPERTY(EditAnywhere)
	int32 HordeCommonCount = 14;
	// 무리 N번마다 특수 좀비 1마리 (0이면 없음)
	UPROPERTY(EditAnywhere)
	int32 HordeSpecialEvery = 3;
	// 헬기가 도착한 뒤에도 무리를 계속 보내는가
	UPROPERTY(EditAnywhere)
	bool bHordeWhileWaiting = true;
	// 이 이름으로 시작하는 액터 위치에서 무리가 나온다
	UPROPERTY(EditAnywhere)
	FString HordeSpawnPrefix = "FinaleHordeSpawn";

	// 헬기 (씬의 스켈레탈 메시 액터 이름). 도착 전에는 숨긴다
	UPROPERTY(EditAnywhere)
	FString HeliActorName = "EscapeHeli";
	// 탈출 영역 (bEndSaferoom = false인 ASaferoomVolume. NextMapPath·bCampaignFinale을 통계 화면에 쓴다)
	UPROPERTY(EditAnywhere)
	FString EscapeZoneName = "HeliEscapeZone";

	// 헬기 도착 시퀀스 (카메라 컷 없음). 비어 있거나 못 읽으면 헬기를 바로 제자리에 띄운다
	UPROPERTY(EditAnywhere)
	FString ArriveSequence = "Sequences/L4DCity2_HeliArrive.sequence";
	// 탈출 컷씬 시퀀스 (카메라 컷). 마지막 프레임에서 멈춘 채 통계 화면을 띄운다
	UPROPERTY(EditAnywhere)
	FString EscapeSequence = "Sequences/L4DCity2_HeliEscape.sequence";
	UPROPERTY(EditAnywhere)
	FString EndingMusicPath;
	// 시퀀스를 못 읽었을 때 쓰는 길이 (초)
	UPROPERTY(EditAnywhere)
	float FallbackArriveDuration = 8.0f;
	UPROPERTY(EditAnywhere)
	float FallbackEscapeDuration = 6.0f;

	// 탈출 컷씬 뒤 검은 화면 크레딧 (초): 페이드 인 → 유지 → 페이드 아웃
	UPROPERTY(EditAnywhere)
	float CreditsFadeIn = 1.5f;
	UPROPERTY(EditAnywhere)
	float CreditsHold = 4.0f;
	UPROPERTY(EditAnywhere)
	float CreditsFadeOut = 1.5f;

	// 크레딧이 나온 지 Elapsed초일 때의 불투명도 (0~1)
	float GetCreditsOpacity(float Elapsed) const;
	float GetEscapedOpacity(float CreditsElapsed) const;

	// 개발자 모드 (서버): 버티기 남은 시간을 Seconds로 맞춘다. 무전 전이면 바로 무전을 시작한다
	bool DebugSetHoldoutSecondsLeft(float Seconds);

private:
	void InitializePresentation();
	void StartHoldout();
	void TickServer(float DeltaTime);
	void TickPresentation(float DeltaTime);
	void SetPhase(int32 NewPhase);
	bool ApplyPhasePresentation(int32 NewPhase);
	void SpawnHorde();
	bool AreAllSurvivorsInside(const FVector& Center, const FVector& Extent) const;
	AActor* FindActorNamed(const FString& Name) const;
	ASaferoomVolume* FindEscapeZone() const;
	// 시퀀스를 직접 소유해 재생한다 (클라이언트 월드에서도 액터 스폰 없이 동작). 성공하면 true
	bool PlaySequence(const FString& Path, bool bCinematic, bool bJumpToEnd = false);
	void ReleaseSequence(bool bResetOverlay);
	float GetSequenceDuration(const FString& Path, float Fallback) const;
	void SetSurvivorsCinematic(bool bCinematic);

	UStaticMeshComponent* RadioMesh = nullptr;
	UAudioComponent* EndingMusic = nullptr;
	float EndingMusicStartTime = -1.0f;

	UPROPERTY(Replicated)
	int32 Phase = EHeliFinalePhase::Idle;
	// 남은 버티기 시간 (초, HUD 표시용)
	UPROPERTY(Replicated)
	int32 HoldoutSecondsLeft = 0;

	// 서버 전용
	float PhaseElapsed = 0.0f;
	float HordeTimer = 0.0f;
	int32 HordeCount = 0;
	float PhaseDuration = 0.0f;

	// 모든 머신: 이미 보여 준 단계와 현재 재생 중인 시퀀스
	int32 PresentedPhase = EHeliFinalePhase::Idle;
	bool bEscapeSequenceStarted = false;
	ULevelSequence* ActiveSequence = nullptr;
	ULevelSequencePlayer* ActiveSequencePlayer = nullptr;
};
