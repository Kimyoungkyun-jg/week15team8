#pragma once

#include "GameFramework/Actor.h"
#include "MovieScene/MovieSceneSequencePlayer.h"
#include <functional>
#include "LevelSequenceActor.generated.h"

class ULevelSequence;
class ULevelSequencePlayer;

// UE ALevelSequenceActor: 레벨에 놓으면 BeginPlay 때 시퀀스를 불러와 재생한다.
// UE는 PlaybackSettings 구조체를 UPROPERTY로 노출한다. 이 엔진은 USTRUCT 리플렉션이 없어 필드를 펼쳐 둔다.
UCLASS()
class ALevelSequenceActor : public AActor
{
	GENERATED_BODY()

public:
	ALevelSequenceActor();
	~ALevelSequenceActor() override;

	void BeginPlay() override;
	void Tick(float DeltaTime) override;
	void TickReplicatedPresentation(float DeltaTime) override;
	void EndPlay() override;

	// 시퀀스를 불러와 플레이어를 만든다 (BeginPlay에서 자동, CreateLevelSequencePlayer에서 직접)
	bool InitializePlayer();
	ULevelSequencePlayer* GetSequencePlayer() const { return SequencePlayer; }
	ULevelSequence* GetSequence() const { return LevelSequence; }

	FMovieSceneSequencePlaybackSettings MakePlaybackSettings() const;
	void ApplyPlaybackSettings(const FMovieSceneSequencePlaybackSettings& Settings);

	// 서버가 호출하면 서버와 모든 클라이언트에서 시퀀스를 동시에 재생하거나 정지한다
	UFUNCTION(NetMulticast, Reliable)
	void MulticastPlay();
	UFUNCTION(NetMulticast, Reliable)
	void MulticastStop();

	// 시퀀스 재생이 끝났을 때 외부 관리자가 구독하는 콜백
	std::function<void(ALevelSequenceActor*)> OnSequenceFinished;

	// UE TSoftObjectPtr<ULevelSequence> LevelSequenceAsset 대응
	UPROPERTY(EditAnywhere)
	FString LevelSequenceAsset = "Assets/Sequences/Demo.sequence";

	// PlaybackSettings
	UPROPERTY(EditAnywhere)
	bool bAutoPlay = true;
	UPROPERTY(EditAnywhere)
	int32 LoopCount = 0;            // 0 = 반복 없음, -1 = 무한
	UPROPERTY(EditAnywhere)
	float PlayRate = 1.0f;
	UPROPERTY(EditAnywhere)
	float StartTime = 0.0f;
	UPROPERTY(EditAnywhere)
	bool bDisableCameraCuts = false;
	UPROPERTY(EditAnywhere)
	bool bPauseAtEnd = false;
	UPROPERTY(EditAnywhere)
	bool bRestoreState = true;      // 끝나면 원래 값으로 (FinishCompletionStateOverride)
	// 재생이 완료되면 다음 프레임에 액터를 자동으로 제거한다
	UPROPERTY(EditAnywhere)
	bool bDestroyOnFinished = false;

private:
	void ReleasePlayer();

	ULevelSequence* LevelSequence = nullptr;
	ULevelSequencePlayer* SequencePlayer = nullptr;
	bool bFinishedPending = false;
	int32 PendingDestroyTicks = -1;
};
