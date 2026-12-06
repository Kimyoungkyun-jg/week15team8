#pragma once

#include "GameFramework/Character.h"
#include "Game/EscapeAugment.h"
#include "Game/GameTypes.h"
#include "SurvivorCharacter.generated.h"

class UCameraComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class USurvivorHealthComponent;
class UStatComponent;
class UInventoryComponent;
class UWeaponComponent;
class UInteractionComponent;
class UWeaponFeelComponent;
class AInteractableActor;
class APickupActor;
struct FInteraction;
struct FEscapeSurvivorState;

// 플레이어 생존자. 행동 규칙은 컴포넌트가 갖고, 이 클래스는 입력을 받아 나눠주고 상태 전환을 묶는다.
//
// 애니메이션 그래프에 넘기는 변수 (Tick)
//   하체:  Speed, Direction, bCrouch, bFalling, bDowned
//   하체:  bDead
//   상체:  SurvivorAimPitch (AimOffset1D 예정), WeaponPose (0 = 총, 1 = 근접)
//          엔진이 "AimPitch"를 스프링암 기준으로 매 프레임 덮어쓰므로 이름을 따로 쓴다
//   몽타주 (상체 Slot "UpperBody"): SurvivorMontage 경로 참고
// 그래프·몽타주: Content/Animations/Survivor/ (UAL2 임시 클립, 실제 애셋이 오면 클립 경로만 바꾼다)
namespace SurvivorMontage
{
	constexpr const char* Shove = "Animations/Survivor/Shove.animmontage";
	constexpr const char* Swing = "Animations/Survivor/Swing.animmontage";
	constexpr const char* UseItem = "Animations/Survivor/UseItem.animmontage";
	constexpr const char* HealSelf = "Animations/Survivor/HealSelf.animmontage";     // 키트로 자신 치료
	constexpr const char* HealFriend = "Animations/Survivor/HealFriend.animmontage"; // 키트로 동료 치료 (치료하는 쪽)
	// TODO Fire, Reload: UAL2에 총 클립이 없다. 총 애니메이션 애셋이 오면 추가한다
}

UCLASS()
class ASurvivorCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASurvivorCharacter();
	void CalcCamera(float DeltaTime, FMinimalViewInfo& OutPOV) override;

	// ---------------- 입력: SurvivorPlayerController가 호출 ----------------
	void OnPrimary(bool bDown);        // 좌클릭: 발사·휘두르기 / 나에게 회복 아이템 사용
	void OnSecondary(bool bDown);      // 우클릭: 동료 조준 + 회복 아이템 → 사용·건네주기, 아니면 밀치기
	void OnInteract(bool bDown);       // E: 크로스헤어 레이 → 픽업·물체·빈사 동료
	void OnReload();                   // R
	void OnCrouch(bool bDown);         // Ctrl (누르는 동안)
	void OnAim(bool bDown);            // 휠 클릭: 저격소총 정조준 토글 (누를 때마다 켜고 끈다)
	void OnSelectSlot(int32 Index);    // 1~5 (0부터)
	void OnWheel(int32 Direction);     // 휠: 다음·이전 슬롯
	void OnLastSlot();                 // Q
	void OnToggleFlashlight();         // F
	void OnToggleDebugView();          // F5: 1인칭 → 3인칭 → 3인칭 Orbit 순환 전환
	bool IsOrbitCamera() const { return IsSurvivorDead() || bPinnedView || DebugViewMode == 2; }
	// 특수 좀비(Smoker·Hunter·Charger)에게 붙잡혀 있는가. 복제된 좀비 상태로 판정하므로 클라이언트에서도 맞다
	bool IsPinnedBySpecialZombie() const;
	class AZombieActor* FindSpecialHolder() const;   // 나를 붙잡고 있는 특수 좀비 (없으면 nullptr)
	void AddOrbitInput(float DeltaYaw, float DeltaPitch);
	void OnDebugToggleZombieFreeze();  // F6: 모든 좀비 이동·공격 정지 토글
	void OnDebugSpawnZombie(UClass* ZombieClass = nullptr); // 조준한 곳에 좀비 한 마리 소환
	void OnDebugCycleCharacter();      // C: 생존자 4인 메시 순환 전환 (애니메이션 공유 확인용)
	// 개발자 모드 (서버)
	void OnDebugKillTargetingSpecials();             // 나를 노리거나 붙잡은 특수 좀비를 죽인다
	void OnDebugGiveWeapon(EItemId Item);            // 무기를 꽉 찬 상태로 지급. 같은 슬롯 무기는 발밑에 떨군다
	void OnDebugTravel(const FString& MapPath);      // 증강·인벤토리를 저장하고 모두 함께 맵을 옮긴다
	void OnDebugSetFinaleRadioSeconds(float Seconds); // 헬기 피날레 무전 남은 시간 지정
	void OnDebugHeal();                              // 체력을 최대로 채운다 (임시 체력은 넘친 만큼 깎인다)
	void OnDebugRevive();                            // 빈사면 바로 일으키고, 사망이면 부활 지점에서 바로 부활
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDebugTravel(FString MapPath);
	// 콘솔 play debug mode: 무적 + 비행 토글. 비행 중 Q 상승, E 하강
	void ToggleDebugMode();
	bool IsDebugFly() const { return bDebugFly; }
	void SetDebugFlyInput(float InUp) { DebugFlyInput = InUp; }

	// 생존자 캐릭터 외형 교체 (0=Nick, 1=Coach, 2=Rochelle, 3=Ellis)
	void SetSurvivorCharacterIndex(int32 Index);
	int32 GetSurvivorCharacterIndex() const { return SurvivorCharacterIndex; }

	// 지역 통계 (세이프룸 도착 화면). 서버에서만 센다.
	// UE라면 APlayerState에 둘 값이지만 이 엔진엔 PlayerState가 없고, 생존자 폰은 사망 후에도 같은 액터로 부활한다
	void RecordZombieKill(bool bSpecial, bool bMelee);
	int32 GetCommonKills() const { return StatCommonKills; }
	int32 GetSpecialKills() const { return StatSpecialKills; }
	int32 GetMeleeKills() const { return StatMeleeKills; }
	// 로비에서 정한 유저 이름 (통계 화면에 "유저(캐릭터)"로 표시)
	const FString& GetPlayerName() const { return PlayerName; }
	void SetPlayerName(const FString& InName) { PlayerName = InName; }
	UFUNCTION()
	void OnRep_SurvivorCharacterIndex();
	void SetBaseMoveSpeeds(float Walk, float Crouch);

	// ---------------- 조회 ----------------
	FVector GetAimOrigin() const;      // 눈(1인칭 카메라) 위치. 레이캐스트 시작점
	FVector GetAimDirection() const;   // 카메라 정면
	// 크로스헤어가 보는 생존자 (MaxDistance 안). 없으면 nullptr
	ASurvivorCharacter* TraceSurvivor(float MaxDistance) const;
	// 크로스헤어가 보는 액터 (픽업·물체·생존자). 없으면 nullptr
	AActor* TraceInteractTarget(float MaxDistance) const;
	const AInteractableActor* FindAvailableInteractable() const;
	// 빈사·사망·상호작용 중·슬롯 전환 중이면 false
	bool CanAct() const;
	bool IsCrouching() const { return bCrouching; }
	float GetCrouchBlend() const { return CrouchBlend; }
	ELifeState GetLifeState() const;
	bool IsLowHealth() const;
	bool ShouldShowHealthEffects() const;
	bool IsSurvivorDead() const override;
	void TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator) override;
	void TakeZombieMeleeDamage(int32 DamageAmount, AActor* DamageInstigator) override;

	// 빈사 동료를 일으키는 상호작용. 빈사가 아니면 false
	bool MakeReviveInteraction(ASurvivorCharacter* Reviver, FInteraction& OutInteraction);

	USurvivorHealthComponent* GetHealth() const { return Health; }
	UStatComponent* GetStats() const { return Stats; }
	UInventoryComponent* GetInventory() const { return Inventory; }
	UWeaponComponent* GetWeapon() const { return Weapon; }
	UInteractionComponent* GetInteraction() const { return Interaction; }
	UWeaponFeelComponent* GetWeaponFeel() const { return WeaponFeel; }
	UStaticMeshComponent* GetWeaponMesh() const { return WeaponMesh; }
	UCameraComponent* GetCamera() const { return Camera; }

	// 사망하고 RespawnDelay(10초) 뒤 부활 지점에서 기본 장비(권총)로 다시 시작한다
	void Respawn(const FVector& Location, const FRotator& Rotation);
	// 부활 지점: 처음 시작한 자리. 세이프하우스 등에서 바꿀 수 있다
	void SetRespawnPoint(const FVector& Location, const FRotator& Rotation) { RespawnLocation = Location; RespawnRotation = Rotation; }
	float GetRespawnTimeLeft() const { return RespawnTimeLeft; }   // 사망 중 부활까지 남은 시간 (그 외 0)

	// 빈사·사망·상호작용 중에는 점프할 수 없다
	virtual bool CanJump() const override;

	virtual void BeginPlay() override;
	virtual void InitializeReplicatedPresentation() override;
	void UpdateLocalPresentation(bool bLocalPlayer);
	void TickClientPresentation(float DeltaTime);
	void CaptureNetworkState(FEscapeSurvivorState& State);
	void ApplyNetworkState(const FEscapeSurvivorState& State);
	UFUNCTION(Client, Reliable)
	void ClientShowAmmoPickup();
	void PlayZombieHitShake();

	bool HasAugment(EEscapeAugment Augment) const { return OwnedAugments.Contains(Augment); }
	bool CanSelfRevive() const;
	int32 GetMagazineCapacity(EItemId Item) const;
	void OnMeleeKills(int32 Count);
	bool CanStartAugmentOffer() const;
	bool CanAcquireAugment(EEscapeAugment Augment) const;
	void OnDebugSpawnAugmentPickup();
	void OnDebugGrantAugment(EEscapeAugment Augment);
	void BeginAugmentOffer(APickupActor& Pickup);
	bool HasAugmentOffer() const { return AugmentOfferId != 0; }
	// 인트로 재생 중, 증강 선택 중, 지역이 끝나 통계를 보는 중, 특수 좀비에게 붙잡힌 중, 차저에게 치여 넘어진 중이면
	// 이동·시점·행동 입력을 막는다 (L4D2처럼 동료가 구해 주기 전에는 스스로 빠져나가지 못한다)
	bool IsInputLocked() const { return bIntroLocked || HasAugmentOffer() || bRoundEndLocked || bHeldBySpecial || StaggerTimeLeft > 0.0f; }
	void SetIntroLocked(bool bLocked) { bIntroLocked = bLocked; }
	UFUNCTION()
	void OnRep_IntroLocked();
	bool IsHeldBySpecial() const { return bHeldBySpecial; }
	// 차저에게 치이는 등으로 잠깐 넘어져 조작하지 못한다 (서버)
	void ApplyStagger(float Duration) override;
	// 특수 좀비에게 잡힌 동안은 충격(탱크 주먹·돌·차저 볼링)에 날아가지 않는다
	void LaunchCharacter(const FVector& Direction, float Strength) override;
	float GetJockeyRideNeckHeight() const override;
	void SetRoundEndLocked(bool bLocked) { bRoundEndLocked = bLocked; }
	// 탈출 컷씬 동안 몸·무기·1인칭 모델을 모두 숨긴다 (각 머신이 직접 부른다. 복제 안 함)
	void SetCinematicHidden(bool bHidden);
	// 맵 이동으로 넘어온 증강을 다시 적용한다 (서버). 클라이언트 표시는 폰이 생긴 뒤 조금 있다 보낸다
	void RestoreAugments(const TArray<int32>& Augments);
	// 맵 이동 때 넘길 체력·인벤토리. 서버만 쓴다. RestoreAugments 뒤에 불러야 최대 체력 증강이 반영된다
	FSurvivorTravelState MakeTravelState() const;
	void RestoreTravelState(const FSurvivorTravelState& State);
	int32 GetAugmentOfferId() const { return AugmentOfferId; }
	uint32 GetAugmentRevision() const { return AugmentRevision; }
	int32 GetAugmentRerollFlags() const { return AugmentRerollFlags; }
	const FEscapeAugmentCards& GetAugmentCards() const { return AugmentCards; }
	const TArray<EEscapeAugment>& GetOwnedAugments() const { return OwnedAugments; }
	EEscapeAugment GetLastAcquiredAugment() const { return LastAcquiredAugment; }

	UFUNCTION(Server, Reliable)
	void ServerAugmentAction(int32 OfferId, int32 Action, int32 Slot, int32 ExpectedCard);

	virtual void Jump() override;
	virtual void Tick(float DeltaTime) override;
	// MaxWalkSpeed = (앉음 ? 1.5 : 3.0) × Stat(MoveSpeed) × (체력 + 임시 < 40 ? 0.7 : 1) × (좀비 피격 1.5초 ? 0.2 : 1)
	virtual void Landed(const FHitResult& Hit) override;   // 낙하 피해 (Tick에서 기록한 직전 낙하 속도 사용)

protected:
	virtual const char* GetAnimationBlueprintPath() const;

private:
	UFUNCTION(Client, Reliable)
	void ClientAugmentState(int32 OfferId, int32 First, int32 Second, int32 Third, int32 RerollFlags, int32 Selected, int32 Removed);

	TArray<EEscapeAugment> GetAvailableAugments() const;
	void PublishAugmentOffer(EEscapeAugment Selected, EEscapeAugment Removed = EEscapeAugment::None);
	void CloseAugmentOffer(EEscapeAugment Selected = EEscapeAugment::None);
	void TickAugmentOffer(float DeltaTime);
	void TickPeriodicAugments(float DeltaTime);
	void AcquireAugment(EEscapeAugment Augment);
	void ApplyAugment(EEscapeAugment Augment);
	void UpdateWeaponAugments(EItemId Equipped);
	void UseSelfRevive();

	FEscapeAugmentCards AugmentCards{};
	TArray<EEscapeAugment> OwnedAugments;
	EEscapeAugment LastAcquiredAugment = EEscapeAugment::None;
	uint32 AugmentRevision = 0;
	uint32 AugmentPickupUUID = 0;
	int32 AugmentOfferId = 0;
	int32 LastAugmentOfferId = 0;
	int32 AugmentRerollFlags = 0;
	float AugmentOfferTimeLeft = 0.0f;
	float HealingFactorElapsed = 0.0f;
	float AmmoSupplyElapsed = 0.0f;
	int32 GenjiStacks = 0;
	bool bUsedAugmentAirJump = false;

	// 상태 전환 (Health 컴포넌트 콜백에서 호출)
	void HandleDowned();     // 눕기, 이동 정지, 보조 무기(근접이면 임시 권총) 강제
	void HandleRevived();
	void HandleDied();       // 래그돌, 인벤토리·스탯 초기화, 부활 타이머 시작
	void HandleDamaged(const FDamageInfo& Info);   // 상호작용 취소 판정 전달, 좀비 피격 감속·화면 흔들림
	void ApplyZombieDamage(int32 DamageAmount, AActor* DamageInstigator, bool bMelee);
	void HandleCurrentSlotChanged(ESlot Slot);     // 무기 메시·자세 교체, 재장전 취소
	void ApplyHeldItem(EItemId Id);                // 손 소켓 무기(3인칭) + 1인칭 뷰모델 모양

	void UseHealItemOnSelf();
	bool UseHealItemOnTarget(ASurvivorCharacter* Target);   // 키트: 치료, 진통제·아드레날린: 건네주기
	// 키트 치료 동작을 상호작용 시간에 맞춰 재생한다. 서버에서 재생한 몽타주는 다른 사람에게 복제된다
	void PlayHealMontage(const char* MontagePath);
	void StopHealMontage();
	void UpdateMovementSpeed();
	void SetCrouchTarget(bool bDown);
	void TickCrouchTransition(float DeltaTime);
	void ResetCrouch();
	float GetEyeHeight() const;    // 캡슐 중심 기준 눈 높이 (서기·앉기·빈사)
	void UpdateCameraLocation();   // 눈 높이 + F5 확인용 3인칭
	float UpdateFirstPersonFocus(float DeltaTime, const FMinimalViewInfo& POV, const FVector& Forward);
	void UpdateFlashlight(float DeltaTime, float HorizontalSpeed, const FRotator& AimRotation);
	void UpdateAnimationVariables(float DeltaTime);

	UCameraComponent* Camera = nullptr;           // 머리 위치. 1인칭
	USpotLightComponent* Flashlight = nullptr;
	bool bFlashlightOn = false;
	float FlashlightSway = 0.0f;
	float FlashlightPhase = 0.0f;
	float NetworkFlashlightMoveSpeed = 0.0f;
	float NetworkFlashlightPitch = 0.0f;
	UStaticMeshComponent* WeaponMesh = nullptr;   // 손 소켓에 붙는 들고 있는 물건
	USurvivorHealthComponent* Health = nullptr;
	UStatComponent* Stats = nullptr;
	UInventoryComponent* Inventory = nullptr;
	UWeaponComponent* Weapon = nullptr;
	UInteractionComponent* Interaction = nullptr;
	UWeaponFeelComponent* WeaponFeel = nullptr;   // 뷰모델·총구 화염·탄착·총소리·반동

	void InitializeVisuals();
	void ApplySurvivorMaterialTuning();

	UPROPERTY(ReplicatedUsing=OnRep_SurvivorCharacterIndex)
	int32 SurvivorCharacterIndex = 0;   // 0=Nick, 1=Coach, 2=Rochelle, 3=Ellis
	UPROPERTY(Replicated)
	int32 StatCommonKills = 0;    // 일반 좀비 처치
	UPROPERTY(Replicated)
	int32 StatSpecialKills = 0;   // 특수 좀비 처치
	UPROPERTY(Replicated)
	int32 StatMeleeKills = 0;     // 근접 무기로 처치 (일반·특수 모두)
	UPROPERTY(Replicated)
	FString PlayerName;
	UPROPERTY(Replicated)
	bool bRoundEndLocked = false;
	UPROPERTY(ReplicatedUsing=OnRep_IntroLocked)
	bool bIntroLocked = false;
	bool bCinematicHidden = false;
	float RestoredAugmentSyncDelay = -1.0f;   // 0 이상이면 이 시간 뒤 클라이언트에 복원된 증강을 알린다
	UPROPERTY(Replicated)
	float BaseMoveSpeed = 3.0f;
	UPROPERTY(Replicated)
	float BaseCrouchMoveSpeed = 1.5f;
	UPROPERTY(Replicated)
	float ReplicatedMaxWalkSpeed = 200.0f;

	uint32 NetworkAimInteractableId = 0;
	EItemId PresentedItem = EItemId::None;
	bool bCrouching = false;
	float CrouchBlend = 0.0f;
	float CrouchStartBlend = 0.0f;
	float CrouchTimeLeft = 0.0f;
	int32 DebugViewMode = 0;   // F5: 0=1인칭, 1=3인칭, 2=3인칭 Orbit
	float FirstPersonFocusDistance = 0.0f;
	bool bPinnedView = false;  // 특수 좀비에게 붙잡혀 3인칭 Orbit으로 본다 (로컬 표시 전용)
	bool bHeldBySpecial = false;   // 이번 프레임에 특수 좀비가 붙잡고 있는지 (서버·클라이언트 모두 좀비 복제 상태로 계산)
	float StaggerTimeLeft = 0.0f;  // 넘어져 조작하지 못하는 남은 시간 (서버)
	FString VictimPoseMontage;     // 지금 재생 중인 붙잡힘 자세 몽타주 (서버)
	bool bMeshAlignedToHolder = false;   // 메시를 붙잡은 좀비 원점에 맞춰 옮겨 두었는가
	FVector MeshRelativeLocationBeforeHold = FVector::ZeroVector;
	FRotator MeshRelativeRotationBeforeHold = FRotator(0.0f, 0.0f, 0.0f);
	void UpdateHeldMeshAlignment(const AZombieActor* Holder);
	void UpdateSpecialHold();
	float DebugOrbitYaw = 180.0f;
	float DebugOrbitPitch = -10.0f;
	FRotator DeathOrbitRotation;   // 사망(캐릭터 Yaw 기준)·붙잡힘(월드 Yaw) Orbit 카메라 각도
	float LastFallSpeed = 0.0f;   // 공중에 있는 동안의 아래 방향 속도 (낙하 피해용)
	FVector RespawnLocation = FVector(0.0f, 0.0f, 0.0f);
	FRotator RespawnRotation = FRotator(0.0f, 0.0f, 0.0f);
	float RespawnTimeLeft = 0.0f;
	float HitSlowTimeLeft = 0.0f;   // 좀비 피격 감속 남은 시간
	bool bDebugFly = false;
	float DebugFlyInput = 0.0f;   // 1 상승, -1 하강
	float DebugSavedGravityScale = 1.0f;
	float DebugSavedAirControl = 0.35f;
};
