#pragma once

#include "Game/GameTypes.h"

// 무기·회복 아이템 수치표. 밸런스 조정은 Content/Scripts/GameTuning.lua의 Items 표에서 한다.
// ItemTable.cpp의 표는 기본값과 종류·슬롯·이름 같은 수치가 아닌 칸을 갖는다.
// 쓰지 않는 칸은 0으로 둔다.
struct FItemDef
{
	EItemId Id = EItemId::None;
	EItemKind Kind = EItemKind::None;
	ESlot Slot = ESlot::None;
	const char* Name = "";
	const char* MeshPath = "";      // 손에 들 메시. 비어 있으면 표시하지 않는다

	// 총기·근접 공용
	float Damage = 0.0f;

	// 총기
	float FireRate = 0.0f;          // 발/초
	bool bAuto = false;             // 누르고 있으면 연사
	int32 MagSize = 0;              // 장탄수
	int32 MaxReserve = 0;           // 최대 소지 탄약. -1 = 무제한 (권총)
	float ReloadTime = 0.0f;        // 초. 샷건은 준비·복귀를 포함한 한 발 장전 기준.
	float SpreadDeg = 0.0f;         // 탄퍼짐 원뿔 반각
	int32 Pellets = 1;              // 한 번 쏠 때 나가는 탄 수 (샷건)
	bool bCanAim = false;           // 휠 클릭 정조준 (저격소총)

	// 근접
	float SwingTime = 0.0f;         // 초
	float Range = 0.0f;             // m
	float ArcDeg = 0.0f;            // 부채꼴 전체 각도

	// 회복 아이템
	float Heal = 0.0f;              // 체력 회복량
	float TempHeal = 0.0f;          // 임시 체력 회복량
	float UseTime = 0.0f;           // 꾹 누르는 시간. 0이면 즉시

	bool IsGun() const { return Kind == EItemKind::Gun; }
	bool IsMelee() const { return Kind == EItemKind::Melee; }
	bool IsHealItem() const { return Kind == EItemKind::Medkit || Kind == EItemKind::Pills || Kind == EItemKind::Adrenaline; }
	bool HasInfiniteReserve() const { return MaxReserve < 0; }
};

// 없는 Id면 EItemId::None 항목을 돌려준다.
const FItemDef& GetItemDef(EItemId Id);

// GameTuning.lua 로더만 쓴다: 수치를 덮어쓸 항목. None이나 없는 Id면 nullptr
FItemDef* GetMutableItemDef(EItemId Id);

// 픽업을 처음 만들 때 쓰는 꽉 찬 상태 (장탄 가득, 탄약 최대).
FInventorySlot MakeFullSlot(EItemId Id);

// 씬·에디터에서 쓰는 영문 키("Pistol", "Medkit" 등, EItemId 이름과 같다). 없으면 EItemId::None
EItemId FindItemIdByKey(const FString& Key);
