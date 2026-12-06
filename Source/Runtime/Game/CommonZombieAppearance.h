#pragma once

#include "Core/Types.h"
#include <random>

namespace CommonZombieAppearance
{
	inline constexpr const char* MeshPaths[] = {
		"FBX/Infected_Common/Infected_Common.fbx.bin",
		"FBX/common_female_tshirt_skirt/common_female_tshirt_skirt.fbx.bin",
		"FBX/common_male_dressshirt_jeans/common_male_dressshirt_jeans.fbx.bin",
		"FBX/common_male_polo_jeans/common_male_polo_jeans.fbx.bin",
		"FBX/common_male_tanktop_overalls/common_male_tanktop_overalls.fbx.bin",
	};
	inline constexpr int32 Count = sizeof(MeshPaths) / sizeof(MeshPaths[0]);

	inline int32 PickRandom()
	{
		static thread_local std::mt19937 Random(std::random_device{}());
		return std::uniform_int_distribution<int32>(0, Count - 1)(Random);
	}

	// 원거리 표시와 전투 Actor가 좀비의 슬롯과 세대에서 같은 외형을 고른다.
	inline int32 FromZombieSlot(uint32 Index, uint32 Generation)
	{
		uint32 Value = (Index ^ (Generation * 0x9e3779b9u)) * 0x85ebca6bu;
		Value ^= Value >> 16;
		return static_cast<int32>(Value % Count);
	}
}
