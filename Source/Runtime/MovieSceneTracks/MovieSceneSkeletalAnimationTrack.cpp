#include "EnginePCH.h"
#include "MovieSceneTracks/MovieSceneSkeletalAnimationTrack.h"
#include "MovieSceneTracks/MovieScenePropertyBinding.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Asset/AssetManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "UObject/UObjectGlobals.h"
#include <algorithm>
#include <cmath>

UAnimSequence* UMovieSceneSkeletalAnimationSection::ResolveAnimation()
{
	if (AnimationPath.empty())
	{
		CachedPath.clear();
		CachedAnimation = nullptr;
		return nullptr;
	}
	if (CachedAnimation && CachedPath == AnimationPath)
		return CachedAnimation;
	CachedPath = AnimationPath;
	CachedAnimation = UAssetManager::LoadAnimSequence(AnimationPath);
	return CachedAnimation;
}

float UMovieSceneSkeletalAnimationSection::GetClipLengthSeconds()
{
	UAnimSequence* Anim = ResolveAnimation();
	return Anim ? Anim->GetPlayLength() : 0.0f;
}

void UMovieSceneSkeletalAnimationSection::Evaluate(const FMovieSceneContext& Context, IMovieScenePlayer& Player, UObject* BoundObject)
{
	USkeletalMeshComponent* SkelComp = MovieSceneHelpers::SkeletalMeshComponentFromRuntimeObject(BoundObject);
	if (!SkelComp) return;

	UAnimSequence* Anim = ResolveAnimation();
	if (!Anim) return;

	if (ShouldRestoreState(Player))
	{
		Player.GetPreAnimatedState().SavePreAnimatedState(SkelComp, MovieScenePreAnimatedType::SkeletalAnimation, [SkelComp]()
		{
			const FString SavedAnimBpPath = SkelComp->GetAnimBlueprintPath();
			UAnimSingleNodeInstance* Existing = SkelComp->GetSingleNodeInstance();
			UAnimationAsset* SavedAsset = Existing ? Existing->GetCurrentAsset() : nullptr;
			const UClass* SavedAssetClass = SavedAsset ? SavedAsset->GetClass() : nullptr;
			uint32 SavedAssetUUID = 0;
			if (SavedAsset) TryGetLiveObjectUUID(SavedAsset, SavedAssetClass, SavedAssetUUID);
			const bool bSavedPlaying = Existing ? Existing->IsPlaying() : false;
			const bool bSavedLoop = Existing ? Existing->IsLooping() : true;
			const float SavedRate = Existing ? Existing->GetPlayRate() : 1.0f;
			const float SavedTime = Existing ? Existing->GetCurrentTime() : 0.0f;

			return [SkelComp, SavedAnimBpPath, SavedAsset, SavedAssetClass, SavedAssetUUID, bSavedPlaying, bSavedLoop, SavedRate, SavedTime]()
			{
				if (!SavedAnimBpPath.empty())
				{
					SkelComp->SetAnimBlueprint(SavedAnimBpPath);
					SkelComp->RefreshAnimationPose();
					return;
				}
				uint32 LiveAssetUUID = 0;
				if (SavedAsset && TryGetLiveObjectUUID(SavedAsset, SavedAssetClass, LiveAssetUUID) && LiveAssetUUID == SavedAssetUUID)
				{
					SkelComp->SetAnimation(SavedAsset);
					if (UAnimSingleNodeInstance* Single = SkelComp->GetSingleNodeInstance())
					{
						Single->SetLooping(bSavedLoop);
						Single->SetPlayRate(SavedRate);
						Single->SetPosition(SavedTime);
						Single->SetPlaying(bSavedPlaying);
					}
					SkelComp->RefreshAnimationPose();
					return;
				}
				SkelComp->SetAnimation(nullptr);
				SkelComp->ResetPose();
				SkelComp->RefreshBoneTransformsNow();
			};
		});
	}

	const FFrameNumber SectionStart = HasStartFrame() ? GetInclusiveStartFrame() : FFrameNumber(0);
	const double ElapsedSeconds = Context.GetFrameRate().AsSeconds(Context.GetTime() - FFrameTime(SectionStart));
	const float ClipLength = Anim->GetPlayLength();
	float LocalTime = StartOffset + static_cast<float>(ElapsedSeconds) * PlayRate;
	if (ClipLength > 0.0f)
	{
		if (bLoop)
		{
			LocalTime = std::fmod(LocalTime, ClipLength);
			if (LocalTime < 0.0f) LocalTime += ClipLength;
		}
		else
		{
			LocalTime = std::clamp(LocalTime, 0.0f, ClipLength);
		}
		if (bReverse)
		{
			LocalTime = ClipLength - LocalTime;
		}
	}
	else
	{
		LocalTime = 0.0f;
	}

	UAnimSingleNodeInstance* Single = SkelComp->GetSingleNodeInstance();
	if (!Single || Single->GetCurrentAsset() != Anim)
	{
		SkelComp->SetAnimation(Anim);
		Single = SkelComp->GetSingleNodeInstance();
	}
	if (!Single) return;

	// 시퀀서가 매 프레임 시간을 직접 제어하므로 단일 노드 자동 진행은 끈다
	Single->SetLooping(bLoop);
	Single->SetPlayRate(PlayRate);
	Single->SetPlaying(false);
	Single->SetPosition(LocalTime);
	SkelComp->RefreshAnimationPose();
}

void UMovieSceneSkeletalAnimationSection::SaveJson(nlohmann::json& Out) const
{
	Super::SaveJson(Out);
	Out["Animation"] = AnimationPath;
	Out["StartOffset"] = StartOffset;
	Out["PlayRate"] = PlayRate;
	Out["Loop"] = bLoop;
	Out["Reverse"] = bReverse;
}

void UMovieSceneSkeletalAnimationSection::LoadJson(const nlohmann::json& In)
{
	Super::LoadJson(In);
	AnimationPath = In.value("Animation", FString());
	StartOffset = In.value("StartOffset", 0.0f);
	PlayRate = In.value("PlayRate", 1.0f);
	bLoop = In.value("Loop", true);
	bReverse = In.value("Reverse", false);
	CachedPath.clear();
	CachedAnimation = nullptr;
}

UMovieSceneSection* UMovieSceneSkeletalAnimationTrack::CreateNewSection()
{
	return NewObject<UMovieSceneSkeletalAnimationSection>(this);
}

UMovieSceneSkeletalAnimationSection* UMovieSceneSkeletalAnimationTrack::AddNewAnimation(const FString& InAnimationPath, FFrameNumber StartTime, FFrameRate TickResolution)
{
	UMovieSceneSkeletalAnimationSection* NewSection = static_cast<UMovieSceneSkeletalAnimationSection*>(CreateNewSection());
	NewSection->AnimationPath = InAnimationPath;
	NewSection->SetStartFrame(StartTime);
	const float ClipLength = NewSection->GetClipLengthSeconds();
	const float DurationSeconds = ClipLength > 0.0f ? ClipLength : 1.0f;
	NewSection->SetEndFrame(StartTime + TickResolution.AsFrameNumber(DurationSeconds));
	AddSection(NewSection);
	return NewSection;
}
