#pragma once

#include "Animation/BonePose.h"
#include "Components/ActorComponent.h"
#include "Game/GameTypes.h"
#include "Game/MeleeCombo.h"
#include "WeaponFeelComponent.generated.h"

class ASurvivorCharacter;
class UAnimSequence;
class UAudioComponent;
class UParticleSystemComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class USceneComponent;
class UStaticMeshComponent;
struct FAnimatedViewModelAssets;
struct FMeleeViewModelAssets;
struct FItemDef;
struct FWeaponSoundCue;

// 임시 무기 모양 (메시 애셋이 오기 전). Cube를 이 크기(m)로 늘려 쓴다.
struct FWeaponPlaceholderShape
{
	FVector Size = FVector(0.0f, 0.0f, 0.0f);   // 0이면 표시하지 않는다
	const char* MaterialPath = "";
	float PitchDeg = 0.0f;                        // 근접무기는 위로 세워 든다
};
const FWeaponPlaceholderShape& GetWeaponPlaceholderShape(EItemId Id);

// 무기 "손맛" 연출만 맡는다: 1인칭 무기(뷰모델), 총구 화염, 탄착 효과, 총소리, 반동.
// 규칙(피해·탄약·쿨타임)은 WeaponComponent가 갖고, 여기는 결과를 보여 주기만 한다.
UCLASS()
class UWeaponFeelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWeaponFeelComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime) override;
	void InitializePresentation();
	void TickClientPresentation(float DeltaTime);

	// ---------------- WeaponComponent·SurvivorCharacter가 호출 ----------------
	void SetHeldItem(EItemId Id);          // 손에 든 물건이 바뀌었을 때 (뷰모델 모양 교체)
	void SetFirstPersonVisible(bool bVisible);   // 1인칭일 때만 뷰모델이 보인다
	void SetReplicatedMovement(float Speed, bool bFalling)
	{
		ReplicatedMoveSpeed = Speed;
		bReplicatedFalling = bFalling;
	}
	void OnGunFired(const FItemDef& Def);  // 총구 화염, 총소리, 반동
	void OnBulletImpact(const FVector& Location, bool bFlesh);   // 맞은 자리 효과 (좀비·생존자 = 피)
	void OnMeleeSwing(EItemId Id);         // 뷰모델 휘두르기 흔들림, 휘두르는 소리
	void OnMeleeComboMove(EItemId Item, EMeleeMove Move, float Duration);
	void OnMeleeHit(EItemId Id, const FVector& Location);   // 근접무기가 몸을 맞힌 소리
	void OnDryFire(EItemId Id);            // 탄약이 하나도 없을 때 방아쇠 소리
	void OnShove();                        // 우클릭 밀치기 뷰모델 모션 (재장전 위에 겹쳐 재생), 휘두르는 소리
	void OnShoveHit(const FVector& Location);   // 밀치기에 좀비가 맞은 소리
	void OnZombieMeleeHit();
	void OnItemPickedUp(EItemId Id);       // 아이템을 주웠을 때 픽업 소리 (서버면 클라이언트에도 전달)
	void OnItemUsed(EItemId Id);           // 진통제·아드레날린 즉시 사용 뷰모델 모션
	void SetInteractionFocus(bool bAvailable) { bHasInteractionFocus = bAvailable; }

private:
	struct FActionPoseBlend
	{
		void Begin(float Seconds);
		float GetWeight(float Elapsed) const;
		void Apply(FCompactPose& Pose, float Weight);

		FCompactPose LastPose;
		FCompactPose SourcePose;
		float Duration = 0.0f;
	};

	struct FAnimatedViewModel
	{
		USkeletalMeshComponent* Mesh = nullptr;
		const FAnimatedViewModelAssets* Assets = nullptr;
		UAnimSequence* Fire = nullptr;
		UAnimSequence* Reload = nullptr;
		UAnimSequence* Shove = nullptr;
		FCompactPose ReadyPose;
		TArray<int32> ShoveBones;
		FVector ReadyBarrelBase = FVector::ZeroVector;
		FVector ReadyBarrelDirection = FVector::ZeroVector;
		bool bLoadAttempted = false;
	};
	struct FMeleeViewModel
	{
		USkeletalMeshComponent* Mesh = nullptr;
		const FMeleeViewModelAssets* Assets = nullptr;
		UAnimSequence* Clips[static_cast<uint8>(EMeleeMove::Count)]{};
		FCompactPose ReadyPose;
		bool bLoadAttempted = false;
	};

	ASurvivorCharacter* GetSurvivor() const;
	void ApplyViewModelMesh(EItemId Id);   // 실제 뷰모델에 표시할 메시 교체
	void ShowHeldItem();
	void TickWeaponSwap(float DeltaTime);
	USkeletalMeshComponent* CreateSkeletalViewModel(USkeletalMesh* Mesh, const char* ComponentName);
	void InitializeAnimatedViewModel(FAnimatedViewModel& Model, const FAnimatedViewModelAssets& Assets);
	void InitializeMeleeViewModel(FMeleeViewModel& Model, const FMeleeViewModelAssets& Assets);
	void UpdateViewModelVisibility();
	void ResetViewModelPose();
	void UpdateAnimatedPose(FAnimatedViewModel& Model, float DeltaTime, bool bReloading, float ReloadProgress);
	float GetMeleeMoveTimeLeft() const;
	float GetMeleeStrikeProgress(float TimeLeft, float Recovery) const;
	void UpdateMeleePose(float TimeLeft);
	void InitializePickupArms();
	void TickPickupPoint(float DeltaTime, bool bHandsBusy);
	void BlendPickupPoint(FCompactPose& Pose, USkeletalMeshComponent& Mesh) const;
	void UpdatePickupArms();
	void UpdateViewModelTransform();
	void UpdateFirstPersonFieldOfView();   // 카메라 FOV가 바뀌어도 1인칭 뷰모델은 고정 FOV로 보이게 한다
	void TickHeldItemMotion(float DeltaTime, float Speed, bool bHandsBusy);
	FVector GetHeldItemSwayOffset() const;
	void EjectCase(EItemId Item);
	void PlayPooled(TArray<UParticleSystemComponent*>& Pool, int32& NextIndex, const FVector& Location);

	// 소리 재생. 내가 조종하는 생존자면 2D, 다른 생존자면 그 위치에서 거리 감쇠
	enum class ESoundRange : uint8 { Gunshot, Foley };
	void PlayCue(const FWeaponSoundCue& Cue, ESoundRange Range, float PitchJitter = 0.0f);
	void PlayCueAt(const FWeaponSoundCue& Cue, ESoundRange Range, const FVector& Location);
	bool IsLocallyViewed() const;
	void TickFootsteps(const ASurvivorCharacter& Survivor, bool bIsGrounded, float Speed, float DeltaTime);
	void TickSounds();                     // 재장전 진행도·정조준·회복 키트 사용 변화에 맞춰 소리를 낸다

	// 카메라와 1인칭 뷰모델 사이의 루트. 화면 축(Y·Z)을 늘려 뷰모델만 좁은 FOV로 그린다 (UE5 FirstPersonFieldOfView 대응)
	USceneComponent* FirstPersonRoot = nullptr;
	UStaticMeshComponent* ViewModel = nullptr;     // FirstPersonRoot에 붙는 1인칭 무기
	FAnimatedViewModel PistolViewModel;
	FAnimatedViewModel SMGViewModel;
	FAnimatedViewModel AssaultRifleViewModel;
	FAnimatedViewModel ShotgunViewModel;
	FAnimatedViewModel SniperViewModel;
	FMeleeViewModel KatanaViewModel;
	FMeleeViewModel MacheteViewModel;
	FMeleeViewModel AxeViewModel;
	FMeleeViewModel* ActiveMeleeViewModel = nullptr;
	EItemId AnimatedMeleeItem = EItemId::None;
	EMeleeMove MeleeMove = EMeleeMove::Slash1;
	float MeleeMoveEndTime = 0.0f;
	float MeleeStrikeDuration = 0.0f;
	FAnimatedViewModel* ActiveViewModel = nullptr;
	FActionPoseBlend ActionPoseBlend;
	float GunPoseBlendElapsed = 0.0f;
	float ViewModelPoseBlendWeight = 0.0f;
	const UAnimSequence* ViewModelPoseSequence = nullptr;
	float ViewModelPoseTime = 0.0f;
	float ViewModelPoseShoveTime = 0.0f;
	FVector ViewModelPoseSway = FVector::ZeroVector;
	bool bViewModelPosePointing = false;
	USkeletalMeshComponent* PickupArms = nullptr;
	UAnimSequence* PickupPointSequence = nullptr;
	bool bPickupAssetsAttempted = false;
	bool bHasInteractionFocus = false;
	float PickupPointProgress = 0.0f;
	float ViewModelFireTimeLeft = 0.0f;
	UParticleSystemComponent* Muzzle = nullptr;    // 카메라에 붙는 총구 화염
	UParticleSystemComponent* EjectedCases = nullptr;
	UAudioComponent* ItemAudio = nullptr;          // 회복 키트 붕대 소리처럼 중간에 끊어야 하는 긴 소리
	TArray<UParticleSystemComponent*> SparkPool;
	TArray<UParticleSystemComponent*> BloodPool;
	int32 NextSpark = 0;
	int32 NextBlood = 0;

	EItemId HeldItem = EItemId::None;
	EItemId DisplayedItem = EItemId::None;   // 교체·즉시 사용 연출 중에는 HeldItem과 다를 수 있다
	float WeaponSwapDepth = 0.0f;          // 0이면 기본 자세, 1이면 화면 아래
	bool bFirstPerson = false;
	bool bViewModelHasMesh = false;          // 실제 무기 StaticMesh 사용 여부 (false면 임시 큐브)
	float HeldItemSwayTime = 0.0f;
	float HeldItemSwayWeight = 0.0f;
	FRotator PreviousViewRotation = FRotator(0.0f, 0.0f, 0.0f);
	FVector ViewTurnOffset = FVector::ZeroVector;
	float IdleMotionTime = 0.0f;
	float IdleMotionWeight = 0.0f;
	bool bHasPreviousViewRotation = false;
	float ShotSwayPauseTime = 0.0f;
	float ReplicatedMoveSpeed = 0.0f;
	bool bReplicatedFalling = false;

	float KickBack = 0.0f;                   // 뷰모델이 뒤로 밀린 거리 (m), 매 프레임 0으로 돌아온다
	float KickPitch = 0.0f;                  // 뷰모델이 들린 각도 (도)
	float SwingTime = 0.0f;                  // 근접 휘두르기 남은 시간
	bool bSwingLeftToRight = false;          // 근접 휘두르기 좌↔우 교차 방향
	EItemId SwingWeapon = EItemId::None;     // 휘두르는 무기 (무기마다 궤적이 다르다)

	float ShoveTime = 0.0f;                  // 밀치기 모션 남은 시간
	float ReloadBlend = 0.0f;                // 재장전 자세 부드러운 진입·복귀 가중치 (0~1)
	float StaticReloadProgress = 0.0f;
	float MedkitBlend = 0.0f;                // 체력 회복 키트 사용 자세 가중치 (0~1)
	float MedkitAnimTime = 0.0f;             // 체력 회복 키트 사용 중 누적 시간

	EItemId UsingItemId = EItemId::None;     // 진통제·아드레날린 즉시 사용 연출 대상
	float UseItemTime = 0.0f;                // 즉시 사용 연출 남은 시간

	float RecoilDebt = 0.0f;                 // 반동으로 올라간 시점 중 아직 되돌리지 않은 각도 (도)
	float TimeSinceShot = 0.0f;
	bool bShotgunPumpPending = false;

	// 소리 상태 (TickSounds)
	float FootstepProgress = 0.5f;           // 이동을 시작하면 반 걸음 뒤에 첫 발소리를 낸다
	float LastReloadProgress = -1.0f;        // 지난 프레임 재장전 진행도. 재장전 중이 아니면 -1
	EItemId ReloadSoundItem = EItemId::None; // 재장전 소리를 내는 무기
	bool bWasAiming = false;
	bool bWasUsingMedkit = false;
};
