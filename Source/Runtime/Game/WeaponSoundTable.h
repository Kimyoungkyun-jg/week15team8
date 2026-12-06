#pragma once

#include "Game/GameTypes.h"

// 무기·아이템별 소리 표. ItemTable(수치)과 나란히 두고, 재생은 UWeaponFeelComponent가 한다.
// UE로 치면 무기 클래스의 FireSound·EquipSound·OutOfAmmoSound(USoundCue*) 속성과
// 재장전 몽타주에 꽂힌 AnimNotify_PlaySound 묶음에 해당한다.
// 경로는 ZombieEscape/Content 기준이다. 쓰지 않는 칸은 비워 둔다.

// 소리 하나. 경로가 여러 개면 재생할 때마다 무작위로 하나를 고른다 (USoundCue의 Random 노드)
struct FWeaponSoundCue
{
	static constexpr int32 MaxVariants = 6;
	const char* Paths[MaxVariants] = {};
	float Volume = 1.0f;

	int32 Num() const
	{
		int32 Count = 0;
		while (Count < MaxVariants && Paths[Count]) ++Count;
		return Count;
	}
	bool IsSet() const { return Paths[0] != nullptr; }
};

// 재장전 진행도(0~1)가 Progress를 지나는 순간 내는 소리 (AnimNotify_PlaySound)
struct FReloadSoundCue
{
	float Progress = 0.0f;
	FWeaponSoundCue Cue;
};

struct FWeaponSounds
{
	static constexpr int32 MaxReloadCues = 8;

	FWeaponSoundCue Fire;        // 총 발사
	FWeaponSoundCue DryFire;     // 탄약이 하나도 없을 때 방아쇠
	FWeaponSoundCue Deploy;      // 손에 들 때
	FWeaponSoundCue Zoom;        // 정조준 켤 때
	FWeaponSoundCue Swing;       // 근접 휘두르기 (헛스윙 포함 매번)
	FWeaponSoundCue HitFlesh;    // 근접무기가 좀비·생존자를 맞혔을 때
	FWeaponSoundCue Use;         // 회복 아이템을 다 썼을 때 / 체력 회복 키트 사용 시작
	FReloadSoundCue Reload[MaxReloadCues];   // Progress 오름차순, 비어 있는 칸(Cue 없음)에서 끝난다
	FWeaponSoundCue PumpBack;    // 발사 후 펌프가 뒤끝에 닿을 때
	FWeaponSoundCue PumpForward; // 발사 후 펌프가 원위치에 닿을 때
};

// 없는 Id면 빈 표를 돌려준다.
const FWeaponSounds& GetWeaponSounds(EItemId Id);

// 우클릭 밀치기 소리. 들고 있는 무기와 상관없이 같다 (원작 Weapon.Swing / Weapon.HitInfected)
struct FShoveSounds
{
	FWeaponSoundCue Swing;   // 휘두르는 바람 소리 (헛밀치기 포함 매번)
	FWeaponSoundCue Hit;     // 좀비를 밀쳤을 때 둔탁한 소리
};
const FShoveSounds& GetShoveSounds();

// 아이템 픽업을 주웠을 때 공통으로 내는 소리 (무기는 꺼내는 소리가 따로 함께 난다)
const FWeaponSoundCue& GetPickupSound();
