#pragma once

// 생존자·무기·아이템이 함께 쓰는 공용 타입과 튜닝 값.
// 여러 사람이 이 파일을 기준으로 따로 작업하므로, 바꿀 때는 팀에 알리고 바꾼다.

#include "Containers/Array.h"
#include <cstdint>

class AActor;
enum class EEscapeAugment : int32;

// ---------------- 인벤토리 ----------------

enum class ESlot : uint8
{
	Primary,    // 1: 주무기 (권총 제외 총기)
	Secondary,  // 2: 보조무기 (권총, 근접무기)
	Throwable,  // 3: 투척물 (추가 구현)
	MainHeal,   // 4: 주 회복 아이템 (회복 키트)
	SubHeal,    // 5: 보조 회복 아이템 (진통제, 아드레날린)
	Count,
	None = 255,
};

enum class EItemKind : uint8
{
	None,
	Gun,
	Melee,
	Medkit,
	Pills,
	Adrenaline,
};

enum class EItemId : uint8
{
	None,
	Pistol,
	SMG,
	AssaultRifle,
	Shotgun,
	Sniper,
	Axe,
	Katana,
	Machete,
	Medkit,
	Pills,
	Adrenaline,
	Count,
};

// 슬롯 하나 = 일회용 픽업 하나. 같은 구조라서 교체·드롭이 복사 한 번으로 끝난다.
struct FInventorySlot
{
	EItemId Id = EItemId::None;
	int32 Clip = 0;     // 장탄수
	int32 Reserve = 0;  // 소지 탄약

	bool IsEmpty() const { return Id == EItemId::None; }
	void Reset() { *this = FInventorySlot(); }
};

// 다음 맵으로 넘겨 줄 생존자 한 명의 상태 (UE APlayerState::CopyProperties로 넘기는 값에 해당).
// 이전 월드를 닫기 직전에 서버가 저장하고, 새 맵의 폰에 적용한다.
struct FSurvivorTravelState
{
	bool bValid = false;
	bool bWasDead = false;
	bool bFlashlightOn = false;
	int32 CharacterIndex = 0;
	float Health = 0.0f;
	float TempHealth = 0.0f;
	FInventorySlot Slots[static_cast<int32>(ESlot::Count)];
	ESlot CurrentSlot = ESlot::Secondary;
	ESlot LastSlot = ESlot::None;

	TArray<EEscapeAugment> Augments;
	int32 GenjiStacks = 0;
	float HealingFactorElapsed = 0.0f;
	float AmmoSupplyElapsed = 0.0f;
	float AdrenalineTimeLeft = 0.0f;
};

// ---------------- 스탯 ----------------

// 계산 방식은 구간으로 나뉜다 (StatComponent 참고).
enum class EStat : uint8
{
	// 배율: 기본값 * (1 + 보너스)
	MaxHealth,
	MoveSpeed,
	Damage,
	// 속도: 시간 / (1 + 보너스)
	AttackSpeed,
	ReloadSpeed,
	InteractSpeed,
	// 감소: 값 * max(0, 1 - 보너스)
	Spread,
	DamageTaken,
	Count,
};

// 스탯 수정자의 출처. 같은 출처 + 같은 스탯으로 다시 넣으면 교체된다 (중첩 X).
namespace EStatSource
{
	constexpr uint32 Crouch = 1;
	constexpr uint32 Adrenaline = 2;
	constexpr uint32 AugmentBase = 1000;  // 증강은 AugmentBase + 증강 번호
}

// ---------------- 체력·피해 ----------------

enum class ELifeState : uint8
{
	Alive,
	Downed,
	Dead,
};

enum class EDamageSource : uint8
{
	Zombie,      // 좀비 공격. 상호작용을 취소한다 (일으키기 제외)
	Survivor,    // 아군 사격. 자기 자신의 폭발 피해도 여기에 포함한다
	Fall,        // 낙하. 0이 되면 빈사
	KillVolume,  // 낙사·맵 사망 트리거. 즉시 사망
	Augment,     // 증강의 고정 피해. 피해 배율과 팀원 피해 분담을 다시 적용하지 않는다.
};

struct FDamageInfo
{
	float Amount = 0.0f;
	EDamageSource Source = EDamageSource::Zombie;
	AActor* Instigator = nullptr;
	bool bZombieMelee = false;
};

// ---------------- 튜닝 값 ----------------
// 엔진 길이 단위는 미터(m), 시간은 초(s).
// 여기 값은 기본값이다. 게임이 시작되면 Content/Scripts/GameTuning.lua의 Tuning 표로 덮어쓰고,
// 에디터 플레이 중 그 파일을 저장하면 다시 읽는다 (GameTuningLua.h). 밸런스 조정은 Lua 파일에서 한다.

// 세이프룸 도착 통계 화면 (AEscapeGameMode·AEscapeHUD 공용)
namespace EscapeRoundEnd
{
	constexpr int32 PageCount = 3;          // 특수 좀비 처치 → 근접 처치 → 좀비 처치
	constexpr float PageDuration = 4.0f;    // 한 장을 보여 주는 시간 (초)
	constexpr float TravelDelay = PageCount * PageDuration + 1.0f;   // 서버가 다음 맵으로 보내기까지 (초)
}

namespace GameTuning
{
	// 이동
	inline float MoveSpeed = 3.0f;             // m/s
	inline float CrouchMoveSpeed = 1.5f;       // m/s
	inline float JumpHeight = 1.0f;            // m. JumpZVelocity = sqrt(2 * 9.81 * JumpHeight)
	inline float CrouchSpreadBonus = 0.5f;     // 앉으면 탄퍼짐 * (1 - 0.5)
	inline float LowHealthThreshold = 40.0f;   // 체력 + 임시 체력이 이보다 낮으면
	inline float LowHealthSpeedScale = 0.7f;   // 이동 속도 70%
	inline float ZombieHitSlowTime = 1.5f;     // 좀비에게 맞으면 이 시간 동안 (중첩 없이 갱신)
	inline float ZombieHitSlowScale = 0.4f;    // 이동 속도 40% (저체력 감속과 곱한다)

	// 체력
	inline float DefaultMaxHealth = 100.0f;
	inline float TempHealthDecayPerSec = 1.0f;
	inline float TempHealthKeepHealth = 1.0f;   // 임시 체력이 남아 있으면 체력은 이 값까지만 깎인다
	inline float FriendlyFireScale = 0.05f;    // 아군 사격 95% 감소
	// 낙하 피해 = (착지 속도 - Min) * PerSpeed. 착지 속도 = sqrt(2 * 9.81 * 높이)
	//   점프(1m) 4.4m/s 0 / 3m 7.7m/s 0 / 5m 9.9m/s 19 / 8m 12.5m/s 45 / 12m 15.3m/s 73 / 16m 17.7m/s 97
	inline float FallDamageMinSpeed = 8.0f;    // m/s. 약 3.3m 높이까지는 피해 없음
	inline float FallDamagePerSpeed = 10.0f;

	// 좀비
	inline float ZombieMaxHealth = 100.0f;     // 기획서: 좀비 체력 100 기준
	inline float ZombieAttackDamage = 5.0f;    // 좀비 한 대 피해
	inline float ZombieDetectionRadius = 15.0f;  // m. 이 안의 생존자는 보지 않아도 알아챈다 (기척)
	inline float ZombieSightRadius = 35.0f;      // m. 앞쪽 시야각 안에서 가리는 것 없이 보이면 알아챈다
	inline float ZombieSightHalfAngleDeg = 75.0f; // 시야 반각 (정면 기준 좌우)
	inline float ZombieGunNoiseRadius = 40.0f;   // m. 총소리가 이 안의 좀비를 쏜 사람에게 끌어온다
	inline float ZombieAggroMemory = 5.0f;       // 초. 놓친 뒤에도 이만큼은 마지막 대상을 계속 쫓는다
	inline float ZombieLoseRadius = 50.0f;       // m. 이보다 멀어지면 기억 중이어도 추적을 그만둔다
	inline float ZombieAttackRadius = 1.2f;    // m
	inline float ZombieChaseStopDistance = 0.9f;  // m. 이보다 가까우면 멈춘다 (공격 중에도 이 거리까지 따라간다)
	inline float ZombieAttackCooldown = 1.5f;  // 초
	inline float ZombieWalkSpeed = 6.0f;       // m/s

	// 빈사·부활
	inline float DownedMaxHealth = 100.0f;
	inline float DownedDecayPerSec = 2.0f;
	inline float ReviveTime = 5.0f;
	inline float ReviveHealth = 1.0f;
	inline float ReviveTempHealth = 19.0f;
	inline float RespawnDelay = 10.0f;

	// 인벤토리
	inline float SlotSwitchTime = 0.5f;

	// 밀치기 (테스트 후 조정)
	inline float ShoveRange = 2.0f;            // m
	inline float ShoveAngleDeg = 90.0f;        // 전방 부채꼴 전체 각도
	inline float ShoveStunTime = 1.0f;
	inline float ShovePushDistance = 1.5f;     // m
	inline float ShoveCooldown = 1.0f;

	// 상호작용
	inline float InteractTraceDistance = 2.0f;   // TODO 조정: 크로스헤어 레이 길이 (m)
	inline float InteractCancelDistance = 0.1f;  // 시작 위치에서 10cm 밀려나면 취소
	inline float PickupOutlineRadius = 8.0f;     // 로컬 플레이어에게 아이템 아웃라인을 보여 줄 반경 (m)

	// 아이템 효과
	inline float AdrenalineDuration = 30.0f;
	inline float AdrenalineMoveBonus = 0.2f;
	inline float AdrenalineInteractBonus = 1.0f;  // 상호작용 시간 / 2
}
