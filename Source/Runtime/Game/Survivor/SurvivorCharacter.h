#pragma once

#include "GameFramework/Character.h"
#include "Game/GameTypes.h"
#include "SurvivorCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class USurvivorHealthComponent;
class UStatComponent;
class UInventoryComponent;
class UWeaponComponent;
class UInteractionComponent;
struct FInteraction;

// 플레이어 생존자. 행동 규칙은 컴포넌트가 갖고, 이 클래스는 입력을 받아 나눠주고 상태 전환을 묶는다.
//
// 애니메이션 그래프에 넘기는 변수 (Tick)
//   하체:  Speed, Direction, bCrouch, bFalling, bDowned
//   상체:  AimPitch (AimOffset1D), WeaponPose (0 = 총, 1 = 근접)
//   몽타주 (상체 Slot): Fire, Reload, Shove, Swing, UseItem
UCLASS()
class ASurvivorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASurvivorCharacter();

	// ---------------- 입력: SurvivorPlayerController가 호출 ----------------
	void OnPrimary(bool bDown);        // 좌클릭: 발사·휘두르기 / 나에게 회복 아이템 사용
	void OnSecondary(bool bDown);      // 우클릭: 동료 조준 + 회복 아이템 → 사용·건네주기, 아니면 밀치기
	void OnInteract(bool bDown);       // E: 크로스헤어 레이 → 픽업·물체·빈사 동료
	void OnReload();                   // R
	void OnCrouch(bool bDown);         // Ctrl (누르는 동안)
	void OnAim(bool bDown);            // 휠 클릭: 저격소총 정조준
	void OnSelectSlot(int32 Index);    // 1~5 (0부터)
	void OnWheel(int32 Direction);     // 휠: 다음·이전 슬롯
	void OnLastSlot();                 // Q

	// ---------------- 조회 ----------------
	FVector GetAimOrigin() const;      // 카메라 위치. 레이캐스트 시작점
	FVector GetAimDirection() const;   // 카메라 정면
	// 크로스헤어가 보는 생존자 (MaxDistance 안). 없으면 nullptr
	ASurvivorCharacter* TraceSurvivor(float MaxDistance) const;
	// 크로스헤어가 보는 액터 (픽업·물체·생존자). 없으면 nullptr
	AActor* TraceInteractTarget(float MaxDistance) const;
	// 빈사·사망·상호작용 중·슬롯 전환 중이면 false
	bool CanAct() const;
	bool IsCrouching() const { return bCrouching; }
	ELifeState GetLifeState() const;
	bool IsSurvivorDead() const override;
	void TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator) override;

	// 빈사 동료를 일으키는 상호작용. 빈사가 아니면 false
	bool MakeReviveInteraction(ASurvivorCharacter* Reviver, FInteraction& OutInteraction);

	USurvivorHealthComponent* GetHealth() const { return Health; }
	UStatComponent* GetStats() const { return Stats; }
	UInventoryComponent* GetInventory() const { return Inventory; }
	UWeaponComponent* GetWeapon() const { return Weapon; }
	UInteractionComponent* GetInteraction() const { return Interaction; }
	UCameraComponent* GetCamera() const { return Camera; }

	// 사망 후 부활 지점에서 다시 시작할 때 GameMode가 호출한다. 기본 장비 = 권총
	void Respawn(const FVector& Location, const FRotator& Rotation);

	// 빈사·사망·상호작용 중에는 점프할 수 없다
	virtual bool CanJump() const override;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	// MaxWalkSpeed = (앉음 ? 1.5 : 3.0) × Stat(MoveSpeed) × (체력 + 임시 < 40 ? 0.6 : 1)
	virtual void Landed(const FHitResult& Hit) override;   // 낙하 피해 (Tick에서 기록한 직전 낙하 속도 사용)

protected:
	virtual const char* GetAnimationBlueprintPath() const { return ""; }   // TODO 애니 그래프 경로

private:
	// 상태 전환 (Health 컴포넌트 콜백에서 호출)
	void HandleDowned();     // 눕기, 이동 정지, 보조 무기(근접이면 임시 권총) 강제
	void HandleRevived();
	void HandleDied();       // 래그돌, 인벤토리·스탯 초기화. 부활 예약은 GameMode가 한다
	void HandleDamaged(const FDamageInfo& Info);   // 상호작용 취소 판정 전달
	void HandleCurrentSlotChanged(ESlot Slot);     // 무기 메시·자세 교체, 재장전 취소

	void UseHealItemOnSelf();
	bool UseHealItemOnTarget(ASurvivorCharacter* Target);   // 키트: 치료, 진통제·아드레날린: 건네주기
	void UpdateMovementSpeed();
	void UpdateAnimationVariables(float DeltaTime);

	UCameraComponent* Camera = nullptr;           // 머리 위치. 1인칭
	UStaticMeshComponent* WeaponMesh = nullptr;   // 손 소켓에 붙는 들고 있는 물건
	USurvivorHealthComponent* Health = nullptr;
	UStatComponent* Stats = nullptr;
	UInventoryComponent* Inventory = nullptr;
	UWeaponComponent* Weapon = nullptr;
	UInteractionComponent* Interaction = nullptr;

	bool bCrouching = false;
	float LastFallSpeed = 0.0f;   // 공중에 있는 동안의 아래 방향 속도 (낙하 피해용)
};
