#include "EnginePCH.h"
#include "LevelSequence/LevelSequenceActor.h"

#include "LevelSequence/LevelSequence.h"
#include "LevelSequence/LevelSequencePlayer.h"
#include "Engine/GameInstance.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Render/SceneView.h"
#include "UObject/UObjectGlobals.h"

ALevelSequenceActor::ALevelSequenceActor()
{
	PrimaryActorTick.bCanEverTick = true;
	SetReplicates(true);
}

ALevelSequenceActor::~ALevelSequenceActor()
{
	// 클라이언트는 BeginPlay 없이 파괴될 수 있어 전역 오버레이를 함께 정리한다
	if (SequencePlayer)
	{
		GCameraOverlayDebug = FCameraOverlayDebug{};
		SequencePlayer->DiscardStateAndStop();
	}
	ReleasePlayer();
}

FMovieSceneSequencePlaybackSettings ALevelSequenceActor::MakePlaybackSettings() const
{
	FMovieSceneSequencePlaybackSettings Settings;
	Settings.bAutoPlay = bAutoPlay;
	Settings.LoopCount.Value = LoopCount;
	Settings.PlayRate = PlayRate;
	Settings.StartTime = StartTime;
	Settings.bDisableCameraCuts = bDisableCameraCuts;
	Settings.bPauseAtEnd = bPauseAtEnd;
	Settings.FinishCompletionStateOverride = bRestoreState
		? EMovieSceneCompletionModeOverride::ForceRestoreState
		: EMovieSceneCompletionModeOverride::ForceKeepState;
	return Settings;
}

void ALevelSequenceActor::ApplyPlaybackSettings(const FMovieSceneSequencePlaybackSettings& Settings)
{
	bAutoPlay = Settings.bAutoPlay;
	LoopCount = Settings.LoopCount.Value;
	PlayRate = Settings.PlayRate;
	StartTime = Settings.StartTime;
	bDisableCameraCuts = Settings.bDisableCameraCuts;
	bPauseAtEnd = Settings.bPauseAtEnd;
	bRestoreState = Settings.FinishCompletionStateOverride != EMovieSceneCompletionModeOverride::ForceKeepState;
}

bool ALevelSequenceActor::InitializePlayer()
{
	ReleasePlayer();
	LevelSequence = ULevelSequence::LoadLevelSequence(LevelSequenceAsset);
	if (!LevelSequence) return false;
	SequencePlayer = NewObject<ULevelSequencePlayer>(this);
	SequencePlayer->Initialize(LevelSequence, GetWorld(), MakePlaybackSettings());
	SequencePlayer->OnFinished.Add([this]()
	{
		bFinishedPending = true;
	});
	return true;
}

void ALevelSequenceActor::MulticastPlay_Implementation()
{
	bFinishedPending = false;
	PendingDestroyTicks = -1;
	if (!SequencePlayer) InitializePlayer();
	if (SequencePlayer) SequencePlayer->Play();
	if (UGameInstance* Instance = UGameplayStatics::GetGameInstance(GetWorld()))
	{
		Instance->OnSequencePlayed(this);
	}
}

void ALevelSequenceActor::MulticastStop_Implementation()
{
	bFinishedPending = false;
	if (SequencePlayer) SequencePlayer->Stop();
	// 섹션 완료 모드가 KeepState여도 복구 옵션이 켜져 있으면 전역 오버레이를 초기화한다
	if (bRestoreState) GCameraOverlayDebug = FCameraOverlayDebug{};
	if (UGameInstance* Instance = UGameplayStatics::GetGameInstance(GetWorld()))
	{
		Instance->OnSequenceStopped(this);
	}
}

void ALevelSequenceActor::ReleasePlayer()
{
	delete SequencePlayer;
	SequencePlayer = nullptr;
	delete LevelSequence;
	LevelSequence = nullptr;
}

void ALevelSequenceActor::BeginPlay()
{
	Super::BeginPlay();
	// 기존 씬에 복제 꺼짐으로 저장된 시퀀스 액터도 멀티플레이 동기화 대상으로 등록한다
	if (!GetIsReplicated()) SetReplicates(true);
	if (!SequencePlayer) InitializePlayer();
	if (SequencePlayer && bAutoPlay) SequencePlayer->Play();
}

void ALevelSequenceActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (PendingDestroyTicks >= 0)
	{
		if (PendingDestroyTicks == 0)
		{
			PendingDestroyTicks = -1;
			Destroy();
			return;
		}
		--PendingDestroyTicks;
		return;
	}
	// DeltaTime은 월드 Time Dilation이 적용된 값 (UE도 월드 게임 시간으로 진행)
	if (SequencePlayer) SequencePlayer->Update(DeltaTime);
	if (bFinishedPending)
	{
		bFinishedPending = false;
		if (OnSequenceFinished)
		{
			OnSequenceFinished(this);
		}
		if (bDestroyOnFinished && (!GetWorld() || GetWorld()->HasAuthority()))
		{
			// 멀티캐스트 정지 패킷이 먼저 전송된 뒤 다음 프레임에 제거한다
			PendingDestroyTicks = 1;
		}
	}
}

void ALevelSequenceActor::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	// 클라이언트 월드에서도 복제된 시퀀스 재생을 진행한다
	if (SequencePlayer) SequencePlayer->Update(DeltaTime);
}

void ALevelSequenceActor::EndPlay()
{
	// 월드가 정리되는 중이라 다른 액터가 먼저 지워졌을 수 있다. 되돌리지 않고 버린다
	// 단 Fade/Letterbox 트랙이 쓰는 GCameraOverlayDebug는 월드 밖 전역이라 남기면 PIE 종료·레벨 이동 후에도 남는다.
	// Keep State로 끝난 값(예: 검은 화면)도 이 월드 안에서만 의미가 있으므로 초기화한다
	if (SequencePlayer)
	{
		GCameraOverlayDebug = FCameraOverlayDebug{};
		SequencePlayer->DiscardStateAndStop();
		ReleasePlayer();
	}
	Super::EndPlay();
}
