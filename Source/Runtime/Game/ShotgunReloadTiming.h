#pragma once

#include "Core/Types.h"

namespace ShotgunReloadTiming
{
	// Shotgun_Reload 액션의 60fps 마커. 처음과 끝 자세는 장전당 한 번씩 재생한다.
	inline constexpr float ClipDuration = 64.0f / 60.0f;
	inline constexpr float LoopStart = 12.0f / 60.0f;
	inline constexpr float LoopEnd = 46.0f / 60.0f;
	inline constexpr float LoopDuration = LoopEnd - LoopStart;
	inline constexpr float ShellSeatTime = 36.0f / 60.0f;

	constexpr float GetDuration(int32 ShellCount)
	{
		return ShellCount > 0 ? ClipDuration + (ShellCount - 1) * LoopDuration : 0.0f;
	}
}
