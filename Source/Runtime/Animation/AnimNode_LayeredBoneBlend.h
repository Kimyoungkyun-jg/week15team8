#pragma once

#include "AnimNodeBase.h"
#include "AnimationRuntime.h"
#include <algorithm>

struct FAnimNode_LayeredBoneBlend : public FAnimNode_Base
{
	FPoseLink BasePose;
	FPoseLink BlendPose;
	FString StartBoneName = "spine_01";
	float Alpha = 1.0f;
	bool bMeshSpaceRotationBlend = false;

	void Initialize(const FAnimationInitializeContext& Context) override
	{
		BasePose.Initialize(Context);
		BlendPose.Initialize(Context);
	}

	void Update(const FAnimationUpdateContext& Context) override
	{
		BasePose.Update(Context);
		const float Weight = std::clamp(Alpha, 0.0f, 1.0f);
		if (Weight > 0.0f)
		{
			BlendPose.Update(Context.FractionalWeight(Weight));
		}
		else
		{
			BlendPose.Update(Context.FractionalWeight(0.0f));
		}
	}

	void Evaluate(FPoseContext& Output) override
	{
		BasePose.Evaluate(Output);
		const float Weight = std::clamp(Alpha, 0.0f, 1.0f);
		if (Weight <= 0.0f || StartBoneName.empty())
			return;

		const TArray<FBoneInfo>& RefSkeleton = Output.GetRefSkeleton();
		const int32 NumBones = RefSkeleton.Num();
		// 시작 본과 가지 마스크는 스켈레톤이나 시작 본 이름이 바뀔 때만 다시 만든다
		if (CachedSkeleton != &RefSkeleton || CachedNumBones != NumBones || CachedStartBoneName != StartBoneName)
			RebuildBranchMask(RefSkeleton);
		if (CachedStartBoneIndex < 0)
			return;

		FPoseContext BlendContext(Output);
		BlendPose.Evaluate(BlendContext);

		if (bMeshSpaceRotationBlend)
		{
			BaseCSRot.SetNum(NumBones, false);
			BlendCSRot.SetNum(NumBones, false);
			ResultCSRot.SetNum(NumBones, false);
			for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
			{
				const int32 ParentIdx = RefSkeleton[BoneIdx].ParentIndex;
				const FQuat BaseLocal = Output.Pose[BoneIdx].Rotation.Normalized();
				const FQuat BlendLocal = BlendContext.Pose[BoneIdx].Rotation.Normalized();
				BaseCSRot[BoneIdx] = (ParentIdx >= 0 && ParentIdx < BoneIdx)
					? (BaseCSRot[ParentIdx] * BaseLocal).Normalized() : BaseLocal;
				BlendCSRot[BoneIdx] = (ParentIdx >= 0 && ParentIdx < BoneIdx)
					? (BlendCSRot[ParentIdx] * BlendLocal).Normalized() : BlendLocal;
			}
		}

		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
		{
			if (BranchMask[BoneIdx] == 0)
			{
				if (bMeshSpaceRotationBlend)
					ResultCSRot[BoneIdx] = BaseCSRot[BoneIdx];
				continue;
			}

			Output.Pose[BoneIdx].Location = FMath::Lerp(
				Output.Pose[BoneIdx].Location, BlendContext.Pose[BoneIdx].Location, Weight);
			Output.Pose[BoneIdx].Scale = FMath::Lerp(
				Output.Pose[BoneIdx].Scale, BlendContext.Pose[BoneIdx].Scale, Weight);

			if (!bMeshSpaceRotationBlend)
			{
				Output.Pose[BoneIdx].Rotation = FMath::Slerp(
					Output.Pose[BoneIdx].Rotation, BlendContext.Pose[BoneIdx].Rotation, Weight);
				continue;
			}

			const int32 ParentIdx = RefSkeleton[BoneIdx].ParentIndex;
			const FQuat BlendedCS = FMath::Slerp(BaseCSRot[BoneIdx], BlendCSRot[BoneIdx], Weight).Normalized();
			Output.Pose[BoneIdx].Rotation = (ParentIdx >= 0 && ParentIdx < BoneIdx)
				? (ResultCSRot[ParentIdx].Inverse() * BlendedCS).Normalized() : BlendedCS;
			ResultCSRot[BoneIdx] = BlendedCS;
		}
	}

private:
	void RebuildBranchMask(const TArray<FBoneInfo>& RefSkeleton)
	{
		const int32 NumBones = RefSkeleton.Num();
		CachedSkeleton = &RefSkeleton;
		CachedNumBones = NumBones;
		CachedStartBoneName = StartBoneName;
		CachedStartBoneIndex = -1;
		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
		{
			if (RefSkeleton[BoneIdx].Name == StartBoneName)
			{
				CachedStartBoneIndex = BoneIdx;
				break;
			}
		}
		BranchMask.SetNum(NumBones, false);
		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
			BranchMask[BoneIdx] = 0;
		if (CachedStartBoneIndex < 0)
			return;
		BranchMask[CachedStartBoneIndex] = 1;
		for (int32 BoneIdx = 0; BoneIdx < NumBones; ++BoneIdx)
		{
			const int32 ParentIdx = RefSkeleton[BoneIdx].ParentIndex;
			if (ParentIdx >= 0 && ParentIdx < NumBones && BranchMask[ParentIdx] != 0)
			{
				BranchMask[BoneIdx] = 1;
			}
		}
	}

	// 매 프레임 할당하지 않도록 평가용 임시 배열을 노드가 들고 있는다
	const TArray<FBoneInfo>* CachedSkeleton = nullptr;
	int32 CachedNumBones = -1;
	int32 CachedStartBoneIndex = -1;
	FString CachedStartBoneName;
	TArray<uint8> BranchMask;
	TArray<FQuat> BaseCSRot;
	TArray<FQuat> BlendCSRot;
	TArray<FQuat> ResultCSRot;
};
