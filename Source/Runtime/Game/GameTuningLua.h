#pragma once

#include <cstdint>
#include "Core/EngineString.h"

class AZombieWaveTrigger;
class AZombieSpawnVolume;

// 밸런스 수치를 Content/Scripts/GameTuning.lua에서 읽는다.
//   Tuning 표 → GameTuning:: 값 (GameTypes.h)
//   Items 표  → 무기·회복 아이템 수치 (ItemTable)
// 파일이 없거나 오류가 나면 C++ 기본값(또는 직전에 읽은 값)을 그대로 쓰고 로그만 남긴다.
// 표에 없는 이름(오타)은 경고로 알려 준다.
namespace GameTuningLua
{
	inline constexpr const char* ScriptPath = "Scripts/GameTuning.lua";

	// 처음 부르면 읽고, 그 뒤로는 0.5초마다 파일이 바뀌었는지 보고 바뀌었으면 다시 읽는다.
	// 생존자·좀비 BeginPlay와 생존자 Tick에서 부른다 (어느 프로세스든, 서버·클라이언트 모두 같은 파일을 읽는다)
	void Update();

	// 읽을 때마다 1씩 오른다. 값을 한 번만 복사해 두는 쪽(좀비 이동 속도 등)이 바뀌었는지 볼 때 쓴다
	uint32_t GetVersion();
	float GetSpecialZombieValue(const FString& Kind, const FString& Field, float DefaultValue);

	// 현재 씬에 해당하는 Lua 트리거 볼륨 설정을 액터에 적용한다
	bool ApplyToWaveTrigger(AZombieWaveTrigger& Trigger);
	bool ApplyToSpawnVolume(AZombieSpawnVolume& Volume);
}
