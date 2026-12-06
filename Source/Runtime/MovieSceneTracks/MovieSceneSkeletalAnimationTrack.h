#pragma once

#include "MovieScene/MovieSceneTrack.h"
#include "MovieSceneSkeletalAnimationTrack.generated.h"

class UAnimSequence;

// 바인딩된 스켈레탈 메시 컴포넌트에 애니메이션 클립을 구간 재생하는 섹션
UCLASS()
class UMovieSceneSkeletalAnimationSection : public UMovieSceneSection
{
	GENERATED_BODY()

public:
	UMovieSceneSkeletalAnimationSection() = default;

	void Evaluate(const FMovieSceneContext& Context, IMovieScenePlayer& Player, UObject* BoundObject) override;
	void SaveJson(nlohmann::json& Out) const override;
	void LoadJson(const nlohmann::json& In) override;

	UAnimSequence* ResolveAnimation();
	float GetClipLengthSeconds();

	FString AnimationPath;
	float StartOffset = 0.0f;
	float PlayRate = 1.0f;
	bool bLoop = true;
	bool bReverse = false;

private:
	FString CachedPath;
	UAnimSequence* CachedAnimation = nullptr;
};

// 스켈레탈 메시 액터와 캐릭터용 시퀀서 애니메이션 트랙
UCLASS()
class UMovieSceneSkeletalAnimationTrack : public UMovieSceneTrack
{
	GENERATED_BODY()

public:
	UMovieSceneSkeletalAnimationTrack() = default;

	const char* GetDisplayName() const override { return "Animation"; }
	bool SupportsMultipleSections() const override { return true; }
	UMovieSceneSection* CreateNewSection() override;

	UMovieSceneSkeletalAnimationSection* AddNewAnimation(const FString& InAnimationPath, FFrameNumber StartTime, FFrameRate TickResolution);
};
