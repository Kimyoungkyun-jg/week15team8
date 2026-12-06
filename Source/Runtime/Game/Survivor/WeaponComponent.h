#pragma once

#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include "Game/MeleeCombo.h"
#include "WeaponComponent.generated.h"

class ASurvivorCharacter;
class ULevel;
struct FItemDef;
struct FZombieHandle;

// 들고 있는 무기로 하는 행동: 발사, 근접 공격, 재장전, 밀치기, 정조준.
// 회복 아이템 사용은 InteractionComponent가 맡는다.
UCLASS()
class UWeaponComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponComponent();

	// 좌클릭. 자동 무기는 누르는 동안 연사, 장탄 0이면 자동 재장전.
	void SetTrigger(bool bDown);
	void Reload();
	void CancelReload();                 // 슬롯이 바뀌면 호출 (OnCurrentChanged)
	void CancelMeleeAttack();
	void TryShove();                     // 쿨타임 1초. 재장전 중에도 가능하고 재장전은 끊기지 않는다
	void SetAiming(bool bValue);         // 휠 클릭. bCanAim 무기만, 카메라 FOV만 바꾼다

	bool IsReloading() const { return ReloadTimeLeft > 0.0f; }
	float GetReloadProgress() const;     // 0~1, HUD용
	float GetReloadDuration() const { return ReloadDuration; }
	uint16 GetReloadSequence() const { return ReloadSequence; }
	int32 GetShotgunReloadShellCount() const { return ShotgunReloadShellCount; }
	bool IsAiming() const { return bAiming; }
	const FInventorySlot* GetDownedPistol() const { return bUseDownedPistol ? &DownedPistol : nullptr; }
	void ApplyPresentation(const FInventorySlot& InDownedPistol, bool bInAiming, float ReloadProgress,
		float InReloadDuration, uint16 InReloadSequence,
		int32 InShotgunReloadShellCount, float Spread, float HitAge, const FString& HitText);
	void TickClientPresentation(float DeltaTime);
	// 들고 있는 총의 현재 탄퍼짐(반각, 도). 총이 아니면 -1. 크로스헤어용
	float GetCurrentSpreadDeg();

	// 디버그 HUD용: 마지막으로 맞힌 대상과 남은 체력 ("Zombie1 40")
	const FString& GetLastHitText() const { return LastHitText; }
	float GetLastHitAge() const { return LastHitAge; }

	// 빈사인데 보조 슬롯이 근접무기일 때 쓰는 임시 권총. 빈사에서 벗어나면 사라진다.
	void SetDownedPistol(bool bEnable);

	virtual void TickComponent(float DeltaTime) override;  // 연사·재장전·휘두르기·밀치기 타이머

private:
	ASurvivorCharacter* GetSurvivor() const;
	FInventorySlot* GetActiveWeaponSlot();     // 빈사 임시 권총이 있으면 그것, 아니면 현재 슬롯
	void TryFireOnce();
	void FireGun(const FItemDef& Def, FInventorySlot& Slot);  // 펠릿 수만큼 카메라에서 탄퍼짐 원뿔 안으로 레이캐스트
	void SwingMelee(const FItemDef& Def, EMeleeMove Move);
	void ResetMeleeCombo();
	void SetMeleeCooldown(float Duration);
	void TickMeleeHit();
	void ApplyMeleeHit(ASurvivorCharacter& Survivor, ULevel& Level, const FItemDef& Def, bool bGlassKnife);
	void FinishReload();
	// 샷건은 장전 동작이 한 번 돌 때마다(탄이 약실에 들어가는 프레임) 한 발씩 넣는다. 서버만 호출한다
	void SeatShotgunShells(int32 UpToShell);
	// 순발력 증강: 샷건 장전 중 한 발 이상 들어갔으면 장전을 멈추고 쏠 수 있게 한다
	bool TryInterruptReloadToFire();
	void RefillClipOnKill(bool bSpecial);
	static constexpr int32 VampireMagCommonRefill = 2;   // 일반 좀비 한 마리당 돌아오는 탄
	static constexpr int32 VampireMagSpecialRefill = 5;  // 특수 좀비 한 마리당 돌아오는 탄
	float GetSpreadDeg(const FItemDef& Def) const;            // Def.SpreadDeg에 Spread 스탯(앉기 포함) 적용

	// 피해를 적용하고 이번 타격으로 좀비를 처치했으면 true.
	bool DealDamage(AActor* Target, float Amount);
	bool DealCrowdDamage(FZombieHandle Handle, float Amount, bool bMelee);

	bool bTriggerDown = false;
	bool bAiming = false;
	FString LastHitText;
	float LastHitAge = 1000.0f;
	float SavedFov = 0.0f;               // 정조준 전 FOV (끌 때 되돌린다)
	float FireCooldown = 0.0f;
	float MeleeCooldownEndTime = 0.0f;
	EItemId PendingMeleeHit = EItemId::None;
	float MeleeImpactTime = 0.0f;
	EMeleeMove NextMeleeMove = EMeleeMove::Slash1;
	uint8 QueuedMeleeSlashes = 0;
	float ReloadTimeLeft = 0.0f;
	float ReloadDuration = 0.0f;
	uint16 ReloadSequence = 0;
	uint16 PresentedReloadSequence = 0;
	bool bPresentedReloadFinished = false;
	int32 ShotgunReloadShellCount = 0;
	int32 ShotgunShellsSeated = 0;       // 이번 장전에서 이미 넣은 탄 수
	float ShotgunReloadTimeScale = 1.0f; // 재장전 속도 스탯이 적용된 실제 시간 / 클립 기준 시간
	float ReplicatedSpread = -1.0f;
	float PresentedSpread = -1.0f;
	EItemId PresentedSpreadItem = EItemId::None;
	float ShoveCooldown = 0.0f;

	bool bUseDownedPistol = false;
	FInventorySlot DownedPistol;
};
