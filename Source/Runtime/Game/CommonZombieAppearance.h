#pragma once

#include "Core/Types.h"
#include <random>

class UMaterialInterface;
class USkeletalMesh;
class USkeletalMeshComponent;

namespace CommonZombieAppearance
{
	inline constexpr const char* MeshPaths[] = {
		"FBX/Infected_Common/Infected_Common.fbx.bin",
		"FBX/common_female_tshirt_skirt/common_female_tshirt_skirt.fbx.bin",
		"FBX/common_male_dressshirt_jeans/common_male_dressshirt_jeans.fbx.bin",
		"FBX/common_male_polo_jeans/common_male_polo_jeans.fbx.bin",
		"FBX/common_male_tanktop_overalls/common_male_tanktop_overalls.fbx.bin",
	};
	inline constexpr int32 MeshCount = sizeof(MeshPaths) / sizeof(MeshPaths[0]);
	inline constexpr int32 CompassAppearance = MeshCount;
	inline constexpr int32 Count = MeshCount + 1;

	struct FCompassShirt
	{
		int32 Slot = -1;
		UMaterialInterface* Material = nullptr;
	};

	FCompassShirt GetCompassShirt(const USkeletalMesh* Mesh);
	void ApplyCompassShirt(USkeletalMeshComponent& Component, bool bShowLogo);

	inline int32 GetMeshIndex(int32 Appearance)
	{
		return Appearance == CompassAppearance ? 0 : Appearance;
	}

	inline int32 WithCompassVariant(int32 MeshIndex, bool bShowLogo)
	{
		return MeshIndex == 0 && bShowLogo ? CompassAppearance : MeshIndex;
	}

	inline int32 PickRandom(bool bDefaultMeshOnly = false)
	{
		static thread_local std::mt19937 Random(std::random_device{}());
		const int32 CandidateCount = bDefaultMeshOnly ? 1 : MeshCount;
		const int32 Roll = std::uniform_int_distribution<int32>(0, CandidateCount * 2 - 1)(Random);
		return WithCompassVariant(Roll % CandidateCount, Roll >= CandidateCount);
	}

	// 원거리 표시와 전투 Actor가 좀비의 슬롯과 세대에서 같은 외형을 고른다.
	inline int32 FromZombieSlot(uint32 Index, uint32 Generation)
	{
		uint32 Value = (Index ^ (Generation * 0x9e3779b9u)) * 0x85ebca6bu;
		Value ^= Value >> 16;
		return WithCompassVariant(static_cast<int32>(Value % MeshCount), (Value / MeshCount) % 2u != 0u);
	}
}
