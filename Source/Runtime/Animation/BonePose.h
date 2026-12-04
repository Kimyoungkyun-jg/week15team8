#pragma once

#include "Render/SkeletalMeshData.h"

// UE FCompactPose를 단순화했다. UE의 FCompactPoseBoneIndex 대신 RefSkeleton 본 인덱스를 그대로 쓴다.
// Bones[i]는 RefSkeleton[i]의 부모 기준 로컬 트랜스폼이다.
// 블렌드 노드는 평가할 때마다 임시 포즈(FPoseContext)를 만든다. 캐릭터 수십 개가 매 프레임
// 본 배열을 새로 할당하지 않도록, 다 쓴 배열은 스레드별 풀에 돌려놓고 다음 포즈가 재사용한다.
struct FCompactPose
{
	FCompactPose() = default;
	FCompactPose(const FCompactPose& Other) { CopyFrom(Other); }
	FCompactPose(FCompactPose&& Other) noexcept = default;
	FCompactPose& operator=(const FCompactPose& Other)
	{
		if (this != &Other) CopyFrom(Other);
		return *this;
	}
	FCompactPose& operator=(FCompactPose&& Other) noexcept
	{
		if (this != &Other)
		{
			ReleaseBones();
			Bones = std::move(Other.Bones);
		}
		return *this;
	}
	~FCompactPose() { ReleaseBones(); }

	int32 GetNumBones() const { return Bones.Num(); }
	const TArray<FTransform>& GetBones() const { return Bones; }

	FTransform& operator[](int32 BoneIndex) { return Bones[BoneIndex]; }
	const FTransform& operator[](int32 BoneIndex) const { return Bones[BoneIndex]; }

	void SetNumBones(int32 NumBones)
	{
		AcquireBones(NumBones);
		Bones.SetNum(NumBones, false);
	}

	void ResetToRefPose(const TArray<FBoneInfo>& RefSkeleton)
	{
		AcquireBones(RefSkeleton.Num());
		Bones.SetNum(RefSkeleton.Num(), false);
		for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.Num(); ++BoneIndex)
			Bones[BoneIndex] = RefSkeleton[BoneIndex].LocalBindPose;
	}

private:
	// 프로그램 종료 때 소멸 순서 문제를 피하려고 풀은 일부러 해제하지 않는다
	static std::vector<TArray<FTransform>>& GetBonePool()
	{
		thread_local std::vector<TArray<FTransform>>* Pool = new std::vector<TArray<FTransform>>();
		return *Pool;
	}

	// 용량이 모자랄 때만 풀에서 충분히 큰 배열을 꺼낸다
	void AcquireBones(int32 NumBones)
	{
		if (Bones.Max() >= NumBones) return;
		std::vector<TArray<FTransform>>& Pool = GetBonePool();
		for (size_t i = Pool.size(); i-- > 0;)
		{
			if (Pool[i].Max() < NumBones) continue;
			ReleaseBones();
			Bones = std::move(Pool[i]);
			if (i + 1 != Pool.size()) Pool[i] = std::move(Pool.back());
			Pool.pop_back();
			return;
		}
	}

	void ReleaseBones()
	{
		constexpr size_t MaxPooledPoses = 64;
		if (Bones.Max() <= 0) return;
		std::vector<TArray<FTransform>>& Pool = GetBonePool();
		if (Pool.size() >= MaxPooledPoses) return;
		Bones.Reset();
		Pool.push_back(std::move(Bones));
		Bones = TArray<FTransform>();
	}

	void CopyFrom(const FCompactPose& Other)
	{
		AcquireBones(Other.Bones.Num());
		Bones.SetNum(Other.Bones.Num(), false);
		for (int32 BoneIndex = 0; BoneIndex < Other.Bones.Num(); ++BoneIndex)
			Bones[BoneIndex] = Other.Bones[BoneIndex];
	}

	TArray<FTransform> Bones;
};

// UE FBlendedCurve 자리. 커브를 구현하기 전까지 비어 있으며 블렌딩 시그니처를 과제 코드와 맞춘다.
struct FBlendedCurve
{
};
