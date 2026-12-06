#include "EnginePCH.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/ItemTable.h"
#include "Game/ShotgunReloadTiming.h"
#include "Game/WeaponSoundTable.h"
#include "Animation/AnimSequence.h"
#include "Animation/BonePose.h"
#include "Asset/AssetManager.h"
#include "Audio/SoundAttenuation.h"
#include "Audio/SoundWave.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Game/EscapeNetwork.h"
#include "GameFramework/PlayerController.h"
#include "Math/RandomStream.h"
#include "Particles/ParticleEmitterInstance.h"
#include "Particles/ParticleSystem.h"
#include "Render/SkeletalMesh.h"
#include <cmath>

struct FAnimatedViewModelAssets
{
	const char* ComponentName;
	const char* MeshPath;
	const char* FirePath;
	const char* ReloadPath;
	const char* ShovePath;
	FVector MuzzleOffset;
	FVector EjectionOffset;  // 무기 본 기준 배출구
	FVector BarrelBase;   // 카메라 공간의 총신 시작점 (m)
	float AimDepth;      // 총신 연장선이 카메라 중심축과 만나는 거리 (m)
	float FireKickKey;   // 원본 발사 클립에서 반동이 가장 큰 시각 (초)
	float FireKickTime;
	float FireDuration;
};

struct FMeleeViewModelAssets
{
	EItemId Item;
	const char* ComponentName;
	const char* MeshPath;
	const char* ClipPaths[static_cast<uint8>(EMeleeMove::Count)];
	FVector ReadyOffset;
	float StrikeLift;
};

namespace
{
	// 경로는 ZombieEscape/Content 기준
	const char* const GunMetal = "Materials/Weapon/GunMetal.material";
	const char* const MeleeBlade = "Materials/Weapon/MeleeBlade.material";
	const char* const HealItem = "Materials/Weapon/HealItem.material";
	const char* const MuzzleParticle = "Particles/MuzzleFlash.particle";
	const char* const ViewModelWeaponBone = "ValveBiped.weapon_bone";
	const char* const PickupLeftClavicle = "ValveBiped.Bip01_L_Clavicle";
	const char* const PickupRightClavicle = "ValveBiped.Bip01_R_Clavicle";
	constexpr float ShotgunPumpBackTime = 17.0f / 60.0f;
	constexpr float ShotgunPumpForwardTime = 29.0f / 60.0f;
	constexpr float PickupPointClipDuration = 0.40f;
	constexpr float PickupPointHoldProgress = 11.0f / 24.0f;   // 가리키기 자세가 완성되는 키
	const FVector PickupStaticGripOrigin(0.36f, 0.18f, -0.20f); // 애니메이션의 진통제 파지 기준 위치
	const FAnimatedViewModelAssets PistolAssets{
		"PistolViewModel", "FBX/FirstPerson_Pistol/FirstPerson_Pistol.fbx.bin",
		"FBX/FirstPerson_Pistol/Pistol_Fire.anim.bin", "FBX/FirstPerson_Pistol/Pistol_Reload.anim.bin",
		"FBX/FirstPerson_Pistol/Pistol_Shove.anim.bin", FVector(0.19f, 0.0f, 0.034f), FVector(0.060f, 0.016f, 0.042f),
		FVector(0.435f, 0.117f, -0.125f), 1.25f, 2.0f / 30.0f, 0.028f, 0.23f
	};
	const FAnimatedViewModelAssets SMGAssets{
		"SMGViewModel", "FBX/FirstPerson_SMG/FirstPerson_SMG.fbx.bin",
		"FBX/FirstPerson_SMG/SMG_Fire.anim.bin", "FBX/FirstPerson_SMG/SMG_Reload.anim.bin",
		"FBX/FirstPerson_SMG/SMG_Shove.anim.bin", FVector(0.322f, 0.0f, 0.053f), FVector(0.112f, 0.023f, 0.052f),
		FVector(0.445f, 0.14f, -0.155f), 1.60f, 2.0f / 60.0f, 0.018f, 0.078f
	};
	const FAnimatedViewModelAssets AssaultRifleAssets{
		"AssaultRifleViewModel", "FBX/FirstPerson_AssaultRifle/FirstPerson_AssaultRifle.fbx.bin",
		"FBX/FirstPerson_AssaultRifle/AssaultRifle_Fire.anim.bin", "FBX/FirstPerson_AssaultRifle/AssaultRifle_Reload.anim.bin",
		"FBX/FirstPerson_AssaultRifle/AssaultRifle_Shove.anim.bin", FVector(0.732f, 0.0f, 0.082f), FVector(0.240f, 0.024f, 0.079f),
		FVector(0.38f, 0.143f, -0.186f), 1.95f, 2.0f / 60.0f, 0.022f, 0.092f
	};
	const FAnimatedViewModelAssets ShotgunAssets{
		"ShotgunViewModel", "FBX/FirstPerson_Shotgun/FirstPerson_Shotgun.fbx.bin",
		"FBX/FirstPerson_Shotgun/Shotgun_Fire.anim.bin", "FBX/FirstPerson_Shotgun/Shotgun_Reload.anim.bin",
		"FBX/FirstPerson_Shotgun/Shotgun_Shove.anim.bin", FVector(0.738f, 0.0f, 0.087f), FVector(0.246f, 0.029f, 0.075f),
		FVector(0.345f, 0.140f, -0.190f), 1.93f, 3.0f / 60.0f, 0.032f, 38.0f / 60.0f
	};
	const FAnimatedViewModelAssets SniperAssets{
		"SniperViewModel", "FBX/FirstPerson_Sniper/FirstPerson_Sniper.fbx.bin",
		"FBX/FirstPerson_Sniper/Sniper_Fire.anim.bin", "FBX/FirstPerson_Sniper/Sniper_Reload.anim.bin",
		"FBX/FirstPerson_Sniper/Sniper_Shove.anim.bin", FVector(0.776f, 0.0f, 0.095f), FVector(0.324f, 0.028f, 0.092f),
		FVector(0.410f, 0.150f, -0.220f), 2.10f, 3.0f / 60.0f, 0.032f, 0.40f
	};
	const FMeleeViewModelAssets KatanaAssets{
		EItemId::Katana, "KatanaViewModel", "FBX/FirstPerson_Katana/FirstPerson_Katana.fbx.bin",
		{ "FBX/FirstPerson_Katana/Katana_Slash1.anim.bin", "FBX/FirstPerson_Katana/Katana_Slash2.anim.bin",
			"FBX/FirstPerson_Katana/Katana_Slash3.anim.bin", "FBX/FirstPerson_Katana/Katana_Thrust.anim.bin" },
		FVector(0.045f, -0.012f, 0.048f), 0.035f
	};
	const FMeleeViewModelAssets MacheteAssets{
		EItemId::Machete, "MacheteViewModel", "FBX/FirstPerson_Machete/FirstPerson_Machete.fbx.bin",
		{ "FBX/FirstPerson_Machete/Machete_Slash1.anim.bin", "FBX/FirstPerson_Machete/Machete_Slash2.anim.bin",
			nullptr, "FBX/FirstPerson_Machete/Machete_Shove.anim.bin" },
		FVector(0.225f, -0.040f, 0.048f), 0.0f
	};
	const FMeleeViewModelAssets AxeAssets{
		EItemId::Axe, "AxeViewModel", "FBX/FirstPerson_Axe/FirstPerson_Axe.fbx.bin",
		{ "FBX/FirstPerson_Axe/Axe_Chop.anim.bin", nullptr, nullptr, "FBX/FirstPerson_Axe/Axe_Shove.anim.bin" },
		FVector(0.210f, 0.200f, 0.053f), 0.055f
	};
	const char* const SparkParticle = "Particles/HitParticles.particle";
	const char* const BloodParticle = "Particles/BloodSplatter.particle";
	const char* const GunSound = "Sounds/GunFire.wav";   // 무기 소리 표(WeaponSoundTable)에 총소리가 없을 때만 쓴다

	// 다른 생존자가 낸 소리의 거리 감쇠 (m). 엔진 기본값(400/3600)은 UE의 cm 기준이라 미터 월드에서는 줄지 않는다
	constexpr float GunshotInnerRadius = 8.0f;     // 총소리: 이 안은 그대로
	constexpr float GunshotFalloff = 90.0f;        // 바깥으로 이만큼에서 0
	constexpr float FoleyInnerRadius = 2.0f;       // 재장전·꺼내기·휘두르기
	constexpr float FoleyFalloff = 20.0f;
	constexpr float ReloadFinishThreshold = 0.7f;  // 재장전이 여기까지 왔다가 끝나면 완료로 보고 남은 소리를 낸다

	constexpr int32 ImpactPoolSize = 8;

	// 카메라 기준 뷰모델 위치 (m): 오른쪽 아래. 무기 뒤끝이 카메라 앞 ViewModelNear에 온다
	constexpr float ViewModelNear = 0.42f;
	constexpr float ViewModelRight = 0.2f;
	constexpr float ViewModelDown = -0.2f;
	constexpr float FallbackGunRightOffset = 0.05f;
	// L4D2 1인칭 뷰모델 FOV: 4:3 가로 51도(cl_viewmodelfovsurvivor 기본값) = 세로 약 39.4도.
	// 팔·무기 애니메이션이 이 FOV를 기준으로 만들어져, 더 넓은 카메라 FOV로 그리면 화면 밖에 있어야 할 팔이 보인다.
	constexpr float FirstPersonFieldOfView = 39.4f;
	constexpr float WeaponSwapDrop = 1.25f;
	constexpr float WeaponSwapLowerFraction = 0.4f;
	constexpr float HeldItemSwayPeriod = 1.0f;
	constexpr float HeldItemSwayReferenceSpeed = 3.0f; // 이 수평 속도(m/s)에서 기본 주기를 사용한다
	constexpr float HeldItemSwayHalfWidth = 0.014f;
	constexpr float HeldItemSwayDepth = 0.5f * HeldItemSwayHalfWidth;
	constexpr float HeldItemSwayMinSpeed = 0.05f;
	constexpr float HeldItemSwayBlendSpeed = 10.0f;
	constexpr float BreathingPeriod = 2.8f;
	constexpr float ReloadEnterBlendDuration = 0.10f;
	constexpr float ReloadExitBlendDuration = 0.14f;
	constexpr float MeleeEnterBlendDuration = 0.075f;
	constexpr float ProceduralShotSwayPause = 0.24f;
	constexpr float ViewModelMeshShortNear = 0.34f;   // 권총·SMG 실제 메시 앞 거리
	constexpr float ViewModelMeshLongNear = 0.20f;    // 소총·샷건·저격 실제 메시 앞 거리 (몸 쪽으로 당김)
	constexpr float ViewModelMeshRight = 0.18f;
	constexpr float ViewModelMeshDown = -0.18f;
	constexpr float KickRecoverSpeed = 14.0f;   // 뷰모델 반동이 돌아오는 속도 (1/s)
	constexpr float ShoveDuration = 0.36f;      // 밀치기 연출 길이 (초)
	const FVector ViewModelShovePivot(0.43f, 0.11f, -0.14f);  // 카메라 원점 대신 무기 그립을 기준으로 돌린다
	constexpr float UseItemDuration = 0.48f;    // 진통제·아드레날린 즉시 사용 연출 길이 (초)
	constexpr float PoseBlendSpeed = 10.0f;     // 재장전·회복 키트 자세 진입·복귀 속도 (1/s)

	float SmoothStep(float T)
	{
		const float C = FMath::Clamp(T, 0.0f, 1.0f);
		return C * C * (3.0f - 2.0f * C);
	}

	void BlendPose(FCompactPose& Pose, const FCompactPose& Source, float Weight)
	{
		for (int32 Index = 0; Index < Pose.GetNumBones(); ++Index)
		{
			FTransform& Target = Pose[Index];
			const FTransform& From = Source[Index];
			Target.Location = FMath::Lerp(Target.Location, From.Location, Weight);
			Target.Rotation = FMath::Slerp(Target.Rotation, From.Rotation, Weight).Normalized();
			Target.Scale = FMath::Lerp(Target.Scale, From.Scale, Weight);
		}
	}

	float GetWeaponMotionScale(EItemId Item)
	{
		switch (Item)
		{
		case EItemId::Pistol:
		case EItemId::Machete: return 0.80f;
		case EItemId::SMG: return 0.90f;
		case EItemId::Shotgun:
		case EItemId::Sniper:
		case EItemId::Axe: return 1.18f;
		default: return 1.0f;
		}
	}

	bool CanAnimateWeaponSwap(EItemId PreviousItem, EItemId NextItem)
	{
		const FItemDef& Previous = GetItemDef(PreviousItem);
		const FItemDef& Next = GetItemDef(NextItem);
		return GameTuning::SlotSwitchTime > 0.0f &&
			(Previous.IsGun() || Previous.IsMelee() || Previous.IsHealItem()) &&
			(Next.IsGun() || Next.IsMelee() || Next.IsHealItem());
	}

	FMatrix GetPoseBoneMatrix(const FCompactPose& Pose, const TArray<FBoneInfo>& Bones, int32 Index)
	{
		FMatrix Matrix = FMatrix::Identity;
		for (int32 Bone = Index; Bone >= 0; Bone = Bones[Bone].ParentIndex)
			Matrix = Matrix * Pose[Bone].GetLocalMatrix();
		return Matrix;
	}

	void TransformPoseRoots(FCompactPose& Pose, const TArray<FBoneInfo>& Bones,
		const FQuat& Rotation, const FVector& Translation)
	{
		for (int32 Index = 0; Index < Bones.Num(); ++Index)
		{
			if (Bones[Index].ParentIndex >= 0) continue;
			FTransform& Root = Pose[Index];
			Root.Location = Rotation.RotateVector(Root.Location) + Translation;
			Root.Rotation = Rotation * Root.Rotation;
		}
	}

	float GetFirePoseTime(const FAnimatedViewModelAssets& Assets, float Elapsed, float ClipLength)
	{
		if (Elapsed <= Assets.FireKickTime)
			return Assets.FireKickKey * SmoothStep(Elapsed / Assets.FireKickTime);

		// 샷건은 반동 앞부분만 당겨 펌프 동작과 효과음이 맞물리는 시각을 유지한다.
		const bool bShotgun = &Assets == &ShotgunAssets;
		const float SettleTime = bShotgun ? ShotgunPumpBackTime : Assets.FireDuration;
		if (Elapsed >= SettleTime) return bShotgun ? Elapsed : ClipLength;
		const float SettleKey = bShotgun ? ShotgunPumpBackTime : ClipLength;
		const float Alpha = (Elapsed - Assets.FireKickTime) / (SettleTime - Assets.FireKickTime);
		const float EndTangent = bShotgun ? SettleTime - Assets.FireKickTime : 0.0f;
		return FMath::CubicInterp(Assets.FireKickKey, 0.0f, SettleKey, EndTangent, Alpha);
	}

	float GetMeleeStrikePoseProgress(float Progress, float Impact, float Acceleration)
	{
		// 준비와 회수는 느리고, 타격 키를 지나는 속도는 앞뒤 구간에서 연속이다.
		if (Progress < Impact)
			return Progress - Acceleration * Progress * (1.0f - Progress / Impact);
		return Progress + Acceleration * (Progress - Impact) * ((1.0f - Progress) / (1.0f - Impact));
	}

	float GetShotgunReloadPoseProgress(float ReloadProgress, int32 ShellCount)
	{
		using namespace ShotgunReloadTiming;
		const float Duration = GetDuration(FMath::Max(1, ShellCount));
		const float Time = FMath::Clamp(ReloadProgress, 0.0f, 1.0f) * Duration;
		const float RepeatedTime = Duration - ClipDuration;
		if (Time < LoopStart) return Time / ClipDuration;
		if (Time >= LoopEnd + RepeatedTime) return (Time - RepeatedTime) / ClipDuration;
		const float ClipTime = LoopStart + std::fmod(Time - LoopStart, LoopDuration);
		return ClipTime / ClipDuration;
	}

	// 실제 StaticMesh가 있는 아이템의 1인칭 기본 파지 위치·회전
	void GetViewModelBasePose(EItemId Id, FVector& OutPos, FRotator& OutRot)
	{
		switch (Id)
		{
		case EItemId::AssaultRifle:
		case EItemId::Shotgun:
		case EItemId::Sniper:
			OutPos = FVector(ViewModelMeshLongNear, ViewModelMeshRight, ViewModelMeshDown);
			OutRot = FRotator(0.0f, 0.0f, 0.0f);
			return;

		case EItemId::Axe:
		case EItemId::Katana:
		case EItemId::Machete:
			OutPos = FVector(0.45f, 0.24f, -0.34f);
			OutRot = FRotator(12.0f, -10.0f, -8.0f);
			return;

		case EItemId::Medkit:
			OutPos = FVector(0.38f, 0.22f, -0.22f);
			OutRot = FRotator(0.0f, -25.0f, 0.0f);
			return;

		case EItemId::Pills:
			OutPos = FVector(0.36f, 0.18f, -0.20f);
			OutRot = FRotator(0.0f, 0.0f, 0.0f);
			return;

		case EItemId::Adrenaline:
			OutPos = FVector(0.36f, 0.18f, -0.18f);
			OutRot = FRotator(-15.0f, -20.0f, 0.0f);
			return;

		default:
			OutPos = FVector(ViewModelMeshShortNear, ViewModelMeshRight, ViewModelMeshDown);
			OutRot = FRotator(0.0f, 0.0f, 0.0f);
			return;
		}
	}

	// 근접무기 휘두르기: 예비 동작(들어 올림) → 앞으로 뻗으며 베기 → 회수
	// 3인칭 몽타주(L4D2 클립)와 같은 궤적을 따르게 무기마다 모양을 나눈다
	struct FSwingStyle
	{
		FVector WindPos;
		FRotator WindRot;
		FVector StrikePos;
		FRotator StrikeRot;
		float WindEnd;      // 예비 동작이 끝나는 진행도
		float StrikeEnd;    // 베기가 끝나는 진행도
		float Duration;     // 연출 길이 (초)
		bool bAlternate;    // 좌↔우를 번갈아 휘두르는지
	};

	const FSwingStyle& GetSwingStyle(EItemId Id)
	{
		// 도끼: 머리 위로 크게 들었다가 내려찍는다. 무거워서 느리고 방향이 바뀌지 않는다
		static const FSwingStyle Axe{
			FVector(-0.08f, 0.03f, 0.17f), FRotator(-60.0f, 10.0f, 6.0f),
			FVector(0.16f, -0.08f, -0.20f), FRotator(88.0f, -14.0f, -10.0f),
			0.32f, 0.62f, 0.42f, false };
		// 카타나: 어깨 높이에서 가로로 길게 벤다 (L4D2 w2e / e2w 교차)
		static const FSwingStyle Katana{
			FVector(-0.05f, 0.08f, 0.05f), FRotator(-15.0f, 38.0f, 20.0f),
			FVector(0.20f, -0.38f, -0.02f), FRotator(30.0f, -95.0f, -60.0f),
			0.22f, 0.58f, 0.34f, true };
		// 마체테: 짧게 들어 사선으로 빠르게 내려 벤다
		static const FSwingStyle Machete{
			FVector(-0.03f, 0.05f, 0.10f), FRotator(-35.0f, 22.0f, 18.0f),
			FVector(0.15f, -0.26f, -0.12f), FRotator(72.0f, -55.0f, -40.0f),
			0.18f, 0.52f, 0.26f, true };
		switch (Id)
		{
		case EItemId::Axe:     return Axe;
		case EItemId::Machete: return Machete;
		default:               return Katana;
		}
	}

	void ComputeSwingOffset(float T, const FSwingStyle& Style, bool bLeftToRight, FVector& OutPos, FRotator& OutRot)
	{
		const float Dir = (Style.bAlternate && bLeftToRight) ? -1.0f : 1.0f;

		const FVector WindPos(Style.WindPos.X, Style.WindPos.Y * Dir, Style.WindPos.Z);
		const FRotator WindRot(Style.WindRot.Pitch, Style.WindRot.Yaw * Dir, Style.WindRot.Roll * Dir);
		const FVector StrikePos(Style.StrikePos.X, Style.StrikePos.Y * Dir, Style.StrikePos.Z);
		const FRotator StrikeRot(Style.StrikeRot.Pitch, Style.StrikeRot.Yaw * Dir, Style.StrikeRot.Roll * Dir);

		if (T < Style.WindEnd)
		{
			const float A = SmoothStep(T / Style.WindEnd);
			OutPos = WindPos * A;
			OutRot = FRotator(WindRot.Pitch * A, WindRot.Yaw * A, WindRot.Roll * A);
		}
		else if (T < Style.StrikeEnd)
		{
			const float A = SmoothStep((T - Style.WindEnd) / (Style.StrikeEnd - Style.WindEnd));
			OutPos = FMath::Lerp(WindPos, StrikePos, A);
			OutRot = FRotator(
				FMath::Lerp(WindRot.Pitch, StrikeRot.Pitch, A),
				FMath::Lerp(WindRot.Yaw, StrikeRot.Yaw, A),
				FMath::Lerp(WindRot.Roll, StrikeRot.Roll, A));
		}
		else
		{
			const float A = 1.0f - SmoothStep((T - Style.StrikeEnd) / (1.0f - Style.StrikeEnd));
			OutPos = StrikePos * A;
			OutRot = FRotator(StrikeRot.Pitch * A, StrikeRot.Yaw * A, StrikeRot.Roll * A);
		}
	}

	// 우클릭 밀치기: 무기를 가로로 뉘어 앞으로 강하게 밀어낸 뒤 탄력 있게 복귀
	void ComputeShoveOffset(float T, FVector& OutPos, FRotator& OutRot)
	{
		float Weight = 0.0f;
		if (T < 0.28f)
			Weight = SmoothStep(T / 0.28f);
		else
			Weight = 1.0f - SmoothStep((T - 0.28f) / 0.72f);

		OutPos = FVector(0.22f * Weight, -0.14f * Weight, 0.04f * Weight);
		OutRot = FRotator(10.0f * Weight, -42.0f * Weight, -28.0f * Weight);
	}

	// 재장전: 아래로 기울여 탄창 교체 → 중간 체결 톡 → 복귀 시 노리쇠 킥
	void ComputeReloadOffset(float Progress, FVector& OutPos, FRotator& OutRot)
	{
		float Hold = 1.0f;
		if (Progress < 0.18f)
			Hold = SmoothStep(Progress / 0.18f);
		else if (Progress > 0.82f)
			Hold = 1.0f - SmoothStep((Progress - 0.82f) / 0.18f);

		// 탄창을 끼워 넣는 순간(중반)의 짧은 상향 반동
		float MagBump = 0.0f;
		if (Progress >= 0.44f && Progress <= 0.62f)
			MagBump = std::sin(((Progress - 0.44f) / 0.18f) * PI);

		// 장전 완료 직전(후반)의 노리쇠 체결 킥
		float BoltKick = 0.0f;
		if (Progress >= 0.84f && Progress <= 0.96f)
			BoltKick = std::sin(((Progress - 0.84f) / 0.12f) * PI);

		OutPos = FVector(
			-0.02f * Hold - 0.025f * BoltKick,
			-0.06f * Hold,
			-0.14f * Hold + 0.035f * MagBump);

		OutRot = FRotator(
			22.0f * Hold - 7.0f * MagBump - 6.0f * BoltKick,
			-18.0f * Hold,
			-40.0f * Hold);
	}

	// 체력 회복 키트 5초 사용: 화면 중앙 아래로 당겨 붕대를 감듯 천천히 반복 흔들림
	void ComputeMedkitOffset(float Time, FVector& OutPos, FRotator& OutRot)
	{
		const float Sway = std::sin(Time * 5.0f);
		const float CosSway = std::cos(Time * 5.0f);
		const float Bob = std::sin(Time * 10.0f);

		OutPos = FVector(-0.04f, -0.20f + 0.045f * Sway, 0.04f + 0.025f * Bob);
		OutRot = FRotator(18.0f + 10.0f * Sway, 20.0f * CosSway, 12.0f * Sway);
	}

	// 진통제·아드레날린 즉시 사용 연출
	void ComputeInstantUseOffset(EItemId Id, float T, FVector& OutPos, FRotator& OutRot)
	{
		if (Id == EItemId::Adrenaline)
		{
			// 아드레날린: 중앙으로 들어 올림 → 몸 쪽으로 푹 찌름 → 아래로 빼냄
			const FVector PrepPos(-0.02f, -0.18f, 0.08f);
			const FRotator PrepRot(45.0f, -25.0f, 35.0f);

			const FVector JabPos(-0.18f, -0.18f, -0.06f);
			const FRotator JabRot(55.0f, -25.0f, 35.0f);

			const FVector ExitPos(-0.12f, -0.10f, -0.24f);
			const FRotator ExitRot(20.0f, -10.0f, 10.0f);

			if (T < 0.34f)
			{
				const float A = SmoothStep(T / 0.34f);
				OutPos = PrepPos * A;
				OutRot = FRotator(PrepRot.Pitch * A, PrepRot.Yaw * A, PrepRot.Roll * A);
			}
			else if (T < 0.64f)
			{
				const float A = SmoothStep((T - 0.34f) / 0.30f);
				OutPos = FMath::Lerp(PrepPos, JabPos, A);
				OutRot = FRotator(
					FMath::Lerp(PrepRot.Pitch, JabRot.Pitch, A),
					FMath::Lerp(PrepRot.Yaw, JabRot.Yaw, A),
					FMath::Lerp(PrepRot.Roll, JabRot.Roll, A));
			}
			else
			{
				const float A = SmoothStep((T - 0.64f) / 0.36f);
				OutPos = FMath::Lerp(JabPos, ExitPos, A);
				OutRot = FRotator(
					FMath::Lerp(JabRot.Pitch, ExitRot.Pitch, A),
					FMath::Lerp(JabRot.Yaw, ExitRot.Yaw, A),
					FMath::Lerp(JabRot.Roll, ExitRot.Roll, A));
			}
			return;
		}

		// 진통제: 입 쪽(화면 중앙 위)으로 들어 올림 → 뒤로 기울여 털어 넣음 → 아래로 내림
		const FVector LiftPos(-0.12f, -0.18f, 0.14f);
		const FRotator LiftRot(-35.0f, 0.0f, -20.0f);

		const FVector TipPos(-0.16f, -0.18f, 0.18f);
		const FRotator TipRot(-75.0f, 0.0f, -25.0f);

		const FVector ExitPos(-0.08f, -0.08f, -0.22f);
		const FRotator ExitRot(-10.0f, 0.0f, 0.0f);

		if (T < 0.32f)
		{
			const float A = SmoothStep(T / 0.32f);
			OutPos = LiftPos * A;
			OutRot = FRotator(LiftRot.Pitch * A, LiftRot.Yaw * A, LiftRot.Roll * A);
		}
		else if (T < 0.72f)
		{
			const float SubT = (T - 0.32f) / 0.40f;
			const float A = SmoothStep(FMath::Min(1.0f, SubT * 2.0f));
			const float Shake = std::sin(SubT * PI * 4.0f) * 10.0f;
			OutPos = FMath::Lerp(LiftPos, TipPos, A);
			OutRot = FRotator(
				FMath::Lerp(LiftRot.Pitch, TipRot.Pitch, A) - Shake,
				0.0f,
				FMath::Lerp(LiftRot.Roll, TipRot.Roll, A));
		}
		else
		{
			const float A = SmoothStep((T - 0.72f) / 0.28f);
			OutPos = FMath::Lerp(TipPos, ExitPos, A);
			OutRot = FRotator(
				FMath::Lerp(TipRot.Pitch, ExitRot.Pitch, A),
				0.0f,
				FMath::Lerp(TipRot.Roll, ExitRot.Roll, A));
		}
	}
	// 반동 복구: 마지막 발사 후 RecoilRecoverDelay가 지나면 올라간 시점을 초당 RecoilRecoverSpeed도씩 되돌린다
	// (연사하면 조금씩 올라가고, 멈추면 원래 조준점으로 돌아온다)
	constexpr float RecoilRecoverDelay = 0.12f;
	constexpr float RecoilRecoverSpeed = 12.0f;
	constexpr float RecoilRecoverRatio = 0.8f;   // 올라간 만큼의 80%만 되돌린다 (TODO 조정)

	// 총마다 다른 연출 값 (테스트 후 조정)
	struct FGunFeel
	{
		float CameraKickDeg = 0.0f;   // 쏠 때 시점이 위로 튀는 각도
		float ViewKickBack = 0.0f;    // 뷰모델이 뒤로 밀리는 거리 (m)
	};

	FGunFeel GetGunFeel(EItemId Id)
	{
		switch (Id)
		{
		case EItemId::Pistol:       return { 1.2f, 0.04f };
		case EItemId::SMG:          return { 0.45f, 0.025f };
		case EItemId::AssaultRifle: return { 0.7f, 0.035f };
		case EItemId::Shotgun:      return { 4.0f, 0.10f };
		case EItemId::Sniper:       return { 5.0f, 0.12f };
		default:                    return {};
		}
	}

	FRandomStream& GetFeelRandom()
	{
		static FRandomStream Stream(4321);
		return Stream;
	}
}

const FWeaponPlaceholderShape& GetWeaponPlaceholderShape(EItemId Id)
{
	// 크기 (앞뒤 X, 좌우 Y, 위아래 Z), m
	static const FWeaponPlaceholderShape None;
	static const FWeaponPlaceholderShape Pistol{ FVector(0.20f, 0.04f, 0.11f), GunMetal };
	static const FWeaponPlaceholderShape SMG{ FVector(0.36f, 0.05f, 0.12f), GunMetal };
	static const FWeaponPlaceholderShape Rifle{ FVector(0.60f, 0.05f, 0.11f), GunMetal };
	static const FWeaponPlaceholderShape Shotgun{ FVector(0.70f, 0.06f, 0.09f), GunMetal };
	static const FWeaponPlaceholderShape Sniper{ FVector(0.90f, 0.05f, 0.09f), GunMetal };
	static const FWeaponPlaceholderShape Axe{ FVector(0.55f, 0.05f, 0.08f), MeleeBlade, 50.0f };
	static const FWeaponPlaceholderShape Katana{ FVector(0.80f, 0.03f, 0.05f), MeleeBlade, 50.0f };
	static const FWeaponPlaceholderShape Machete{ FVector(0.50f, 0.03f, 0.07f), MeleeBlade, 50.0f };
	static const FWeaponPlaceholderShape Medkit{ FVector(0.22f, 0.20f, 0.08f), HealItem };
	static const FWeaponPlaceholderShape Pills{ FVector(0.06f, 0.06f, 0.10f), HealItem };
	static const FWeaponPlaceholderShape Adrenaline{ FVector(0.16f, 0.03f, 0.03f), HealItem };

	switch (Id)
	{
	case EItemId::Pistol:       return Pistol;
	case EItemId::SMG:          return SMG;
	case EItemId::AssaultRifle: return Rifle;
	case EItemId::Shotgun:      return Shotgun;
	case EItemId::Sniper:       return Sniper;
	case EItemId::Axe:          return Axe;
	case EItemId::Katana:       return Katana;
	case EItemId::Machete:      return Machete;
	case EItemId::Medkit:       return Medkit;
	case EItemId::Pills:        return Pills;
	case EItemId::Adrenaline:   return Adrenaline;
	default:                    return None;
	}
}

UWeaponFeelComponent::UWeaponFeelComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

ASurvivorCharacter* UWeaponFeelComponent::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetOwner());
}

void UWeaponFeelComponent::BeginPlay()
{
	Super::BeginPlay();
	InitializePresentation();
}

void UWeaponFeelComponent::InitializePresentation()
{
	if (ViewModel) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World || !World->IsGameWorld()) return;
	UCameraComponent* Camera = Survivor->GetCamera();
	if (!Camera) return;

	// 씬에 저장되지 않도록 실행 중에만 붙인다
	FirstPersonRoot = Cast<USceneComponent>(Survivor->AddComponent(USceneComponent::StaticClass(), FName("FirstPersonRoot")));
	if (FirstPersonRoot) FirstPersonRoot->SetupAttachment(Camera, EAttachmentRule::KeepRelative);
	USceneComponent* ViewModelParent = FirstPersonRoot ? FirstPersonRoot : static_cast<USceneComponent*>(Camera);
	ViewModel = Cast<UStaticMeshComponent>(Survivor->AddComponent(UStaticMeshComponent::StaticClass(), FName("ViewModel")));
	if (ViewModel)
	{
		ViewModel->SetupAttachment(ViewModelParent, EAttachmentRule::KeepRelative);
		ViewModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ViewModel->SetCastShadow(false);
		ViewModel->SetVisibility(false);
	}

	Muzzle = Cast<UParticleSystemComponent>(Survivor->AddComponent(UParticleSystemComponent::StaticClass(), FName("MuzzleFlash")));
	if (Muzzle)
	{
		Muzzle->SetupAttachment(Camera, EAttachmentRule::KeepRelative);
		if (UParticleSystem* Template = UAssetManager::LoadParticleSystem(MuzzleParticle))
			Muzzle->InitializeSystem(Template);
		else
			KRS_LOG(Warning, "UWeaponFeelComponent: failed to load {}", MuzzleParticle);
		Muzzle->SetAutoActivate(false);
		Muzzle->SetVisibility(false);
		Muzzle->Deactivate();
	}
	if (UParticleSystem* Template = UAssetManager::LoadParticleSystem("Particles/EjectedCases.particle"))
	{
		EjectedCases = Cast<UParticleSystemComponent>(
			Survivor->AddComponent(UParticleSystemComponent::StaticClass(), FName("EjectedCases")));
		if (EjectedCases)
		{
			EjectedCases->SetupAttachment(nullptr, EAttachmentRule::KeepRelative);
			EjectedCases->InitializeSystem(Template);
		}
	}

	// 회복 키트 붕대 소리: 사용을 취소하면 끊어야 해서 PlaySound2D(재생 후 잊음) 대신 컴포넌트로 둔다
	ItemAudio = Cast<UAudioComponent>(Survivor->AddComponent(UAudioComponent::StaticClass(), FName("ItemAudio")));
	if (ItemAudio)
	{
		ItemAudio->SetupAttachment(Survivor->GetRootComponent(), EAttachmentRule::KeepRelative);
		ItemAudio->AttenuationInnerRadius = FoleyInnerRadius;
		ItemAudio->AttenuationFalloffDistance = FoleyFalloff;
	}

	// 탄착은 월드 좌표를 사용하며 수명은 생존자와 함께 관리한다
	const auto MakePool = [Survivor](TArray<UParticleSystemComponent*>& Pool, const char* Path)
	{
		UParticleSystem* Template = UAssetManager::LoadParticleSystem(Path);
		if (!Template)
		{
			KRS_LOG(Warning, "UWeaponFeelComponent: failed to load {}", Path);
			return;
		}
		for (int32 i = 0; i < ImpactPoolSize; ++i)
		{
			auto* Comp = Cast<UParticleSystemComponent>(Survivor->AddComponent(UParticleSystemComponent::StaticClass(), NAME_None));
			if (!Comp) return;
			Comp->SetupAttachment(nullptr, EAttachmentRule::KeepWorld);
			Comp->InitializeSystem(Template);
			Comp->SetAutoActivate(false);
			Comp->SetVisibility(false);
			Comp->Deactivate();
			Pool.Add(Comp);
		}
	};
	MakePool(SparkPool, SparkParticle);
	MakePool(BloodPool, BloodParticle);

	SetHeldItem(HeldItem);
}

void UWeaponFeelComponent::InitializeAnimatedViewModel(FAnimatedViewModel& Model, const FAnimatedViewModelAssets& Assets)
{
	if (Model.bLoadAttempted) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	if (!Survivor || !Survivor->GetCamera() || !ViewModel) return;
	Model.bLoadAttempted = true;

	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(Assets.MeshPath);
	Model.Fire = UAssetManager::LoadAnimSequence(Assets.FirePath);
	Model.Reload = UAssetManager::LoadAnimSequence(Assets.ReloadPath);
	const int32 WeaponBone = Mesh ? Mesh->FindBoneIndex(ViewModelWeaponBone) : -1;
	if (!Mesh || !Model.Fire || !Model.Reload ||
		Model.Fire->GetPlayLength() <= 0.0f || Model.Reload->GetPlayLength() <= 0.0f ||
		WeaponBone < 0)
	{
		KRS_LOG(Warning, "UWeaponFeelComponent: first-person assets are unavailable for {}", Assets.ComponentName);
		return;
	}

	Model.Shove = UAssetManager::LoadAnimSequence(Assets.ShovePath);
	if (Model.Shove && Model.Shove->GetPlayLength() > 0.0f)
	{
		for (const FBoneAnimationTrack& Track : Model.Shove->GetDataModel()->GetBoneAnimationTracks())
		{
			const int32 BoneIndex = Mesh->FindBoneIndex(Track.Name);
			if (BoneIndex >= 0) Model.ShoveBones.Add(BoneIndex);
		}
	}

	Model.Mesh = CreateSkeletalViewModel(Mesh, Assets.ComponentName);
	if (!Model.Mesh) return;
	Model.Assets = &Assets;
	const TArray<FBoneInfo>& Bones = Model.Mesh->GetBones();
	Model.Fire->GetAnimationPose(0.0f, Model.ReadyPose, Bones, false);
	const FMatrix Weapon = GetPoseBoneMatrix(Model.ReadyPose, Bones, WeaponBone);
	Model.ReadyBarrelBase = Weapon.TransformPosition(FVector(0.0f, Assets.MuzzleOffset.Y, Assets.MuzzleOffset.Z));
	Model.ReadyBarrelDirection = Weapon.TransformVector(FVector(1.0f, 0.0f, 0.0f)).GetSafeNormal();
	UpdateAnimatedPose(Model, 0.0f, false, 0.0f);
}

USkeletalMeshComponent* UWeaponFeelComponent::CreateSkeletalViewModel(USkeletalMesh* Mesh, const char* ComponentName)
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	if (!Survivor || !Survivor->GetCamera() || !ViewModel) return nullptr;
	auto* Component = Cast<USkeletalMeshComponent>(
		Survivor->AddComponent(USkeletalMeshComponent::StaticClass(), FName(ComponentName)));
	if (!Component) return nullptr;
	Component->SetupAttachment(FirstPersonRoot ? FirstPersonRoot : static_cast<USceneComponent*>(Survivor->GetCamera()), EAttachmentRule::KeepRelative);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);
	Component->SetVisibility(false);
	Component->SetSkeletalMesh(Mesh);
	return Component;
}

void UWeaponFeelComponent::InitializePickupArms()
{
	if (bPickupAssetsAttempted || !ViewModel) return;
	bPickupAssetsAttempted = true;
	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>("FBX/FirstPerson_Pickup/FirstPerson_Pickup.fbx.bin");
	PickupPointSequence = UAssetManager::LoadAnimSequence("FBX/FirstPerson_Pickup/Pickup_Point.anim.bin");
	if (Mesh && PickupPointSequence && PickupPointSequence->GetPlayLength() > 0.0f)
		PickupArms = CreateSkeletalViewModel(Mesh, "PickupArms");
	if (!PickupArms)
	{
		PickupPointSequence = nullptr;
		KRS_LOG(Warning, "UWeaponFeelComponent: first-person pickup assets are unavailable");
	}
}

void UWeaponFeelComponent::TickPickupPoint(float DeltaTime, bool bHandsBusy)
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	if (!bFirstPerson || !Survivor || Survivor->GetLifeState() != ELifeState::Alive)
	{
		PickupPointProgress = 0.0f;
		return;
	}

	const bool bShouldPoint = bHasInteractionFocus && !bHandsBusy && Survivor->CanAct();
	if (bShouldPoint) InitializePickupArms();
	const float Step = DeltaTime / PickupPointClipDuration;
	// 완전히 뻗은 키에서 멈춘다. 대상을 놓치면 현재 자세에서 역으로 손을 거둔다.
	PickupPointProgress = FMath::Clamp(PickupPointProgress + (bShouldPoint && PickupPointSequence ? Step : -Step),
		0.0f, PickupPointHoldProgress);
}

void UWeaponFeelComponent::BlendPickupPoint(FCompactPose& Pose, USkeletalMeshComponent& Mesh) const
{
	if (!PickupPointSequence || PickupPointProgress <= 0.0f) return;
	const TArray<FBoneInfo>& Bones = Mesh.GetBones();
	const int32 LeftClavicle = Mesh.GetSkeletalMesh()->FindBoneIndex(PickupLeftClavicle);
	if (LeftClavicle < 0) return;

	FCompactPose PointPose;
	PickupPointSequence->GetAnimationPose(PickupPointProgress * PickupPointSequence->GetPlayLength(), PointPose, Bones, false);
	// 무기마다 몸통 자세가 다르므로 쇄골만 카메라 공간에서 맞춘다. 나머지 왼팔 본은 로컬 자세로 섞는다.
	const FMatrix Parent = GetPoseBoneMatrix(Pose, Bones, Bones[LeftClavicle].ParentIndex);
	const FTransform MeshInCamera(Mesh.GetRelativeRotationQuat(), Mesh.GetRelativeLocation(), Mesh.GetRelativeScale3D());
	const FMatrix ClavicleInCamera = GetPoseBoneMatrix(PointPose, Bones, LeftClavicle);
	PointPose[LeftClavicle] = FTransform(ClavicleInCamera * MeshInCamera.GetLocalMatrix().Inverse() * Parent.Inverse());
	const float Alpha = SmoothStep(PickupPointProgress / 0.28f);
	for (int32 Index = LeftClavicle; Index < Bones.Num(); ++Index)
	{
		int32 Ancestor = Index;
		while (Ancestor > LeftClavicle) Ancestor = Bones[Ancestor].ParentIndex;
		if (Ancestor != LeftClavicle) continue;
		FTransform& Target = Pose[Index];
		const FTransform& Point = PointPose[Index];
		Target.Location = FMath::Lerp(Target.Location, Point.Location, Alpha);
		Target.Rotation = FMath::Slerp(Target.Rotation, Point.Rotation, Alpha).Normalized();
		Target.Scale = FMath::Lerp(Target.Scale, Point.Scale, Alpha);
	}
}

void UWeaponFeelComponent::UpdatePickupArms()
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const UWeaponComponent* Weapon = Survivor ? Survivor->GetWeapon() : nullptr;
	const bool bPointing = PickupPointProgress > 0.0f;
	const bool bScopedPoint = bPointing && Weapon && Weapon->IsAiming();
	const bool bStaticHeld = ViewModel && ViewModel->IsVisible() && DisplayedItem != EItemId::None;
	const bool bShowArms = bFirstPerson && (bScopedPoint ||
		(!ActiveViewModel && !ActiveMeleeViewModel && (bPointing || bStaticHeld)));
	if (bShowArms) InitializePickupArms();
	if (!PickupArms) return;
	PickupArms->SetVisibility(bShowArms);
	if (!bShowArms) return;

	const TArray<FBoneInfo>& Bones = PickupArms->GetBones();
	FCompactPose Pose;
	PickupPointSequence->GetAnimationPose(PickupPointProgress * PickupPointSequence->GetPlayLength(), Pose, Bones, false);
	const int32 RightClavicle = PickupArms->GetSkeletalMesh()->FindBoneIndex(PickupRightClavicle);
	if (RightClavicle >= 0)
	{
		const FMatrix Parent = GetPoseBoneMatrix(Pose, Bones, Bones[RightClavicle].ParentIndex);
		FTransform RightArm(GetPoseBoneMatrix(Pose, Bones, RightClavicle));
		RightArm.Location += bStaticHeld ? ViewModel->GetRelativeLocation() - PickupStaticGripOrigin
			: FVector(0.0f, 0.0f, -WeaponSwapDrop);
		Pose[RightClavicle] = FTransform(RightArm.GetLocalMatrix() * Parent.Inverse());
	}
	PickupArms->SetBoneSpaceTransforms(Pose);
	PickupArms->RefreshBoneTransformsNow();
}

void UWeaponFeelComponent::InitializeMeleeViewModel(FMeleeViewModel& Model, const FMeleeViewModelAssets& Assets)
{
	if (Model.bLoadAttempted || !ViewModel) return;
	Model.bLoadAttempted = true;
	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(Assets.MeshPath);
	bool bReady = Mesh != nullptr;
	for (uint8 Index = 0; Index < static_cast<uint8>(EMeleeMove::Count); ++Index)
	{
		if (!MeleeCombo::SupportsMove(Assets.Item, static_cast<EMeleeMove>(Index))) continue;
		const char* Path = Assets.ClipPaths[Index];
		Model.Clips[Index] = Path ? UAssetManager::LoadAnimSequence(Path) : nullptr;
		bReady &= Model.Clips[Index] && Model.Clips[Index]->GetPlayLength() > 0.0f;
	}
	if (bReady) Model.Mesh = CreateSkeletalViewModel(Mesh, Assets.ComponentName);
	Model.Assets = &Assets;
	if (!Model.Mesh)
	{
		KRS_LOG(Warning, "UWeaponFeelComponent: first-person assets are unavailable for {}", Assets.ComponentName);
		return;
	}
	const TArray<FBoneInfo>& Bones = Model.Mesh->GetBones();
	Model.Clips[0]->GetAnimationPose(0.0f, Model.ReadyPose, Bones, false);
	TransformPoseRoots(Model.ReadyPose, Bones, FQuat::Identity(), Assets.ReadyOffset);
}

void UWeaponFeelComponent::UpdateViewModelVisibility()
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const UWeaponComponent* Weapon = Survivor ? Survivor->GetWeapon() : nullptr;
	const bool bShowHeld = bFirstPerson && (!Weapon || !Weapon->IsAiming());
	const struct
	{
		EItemId Id;
		FAnimatedViewModel& Model;
		const FAnimatedViewModelAssets& Assets;
	} Models[] = {
		{ EItemId::Pistol, PistolViewModel, PistolAssets },
		{ EItemId::SMG, SMGViewModel, SMGAssets },
		{ EItemId::AssaultRifle, AssaultRifleViewModel, AssaultRifleAssets },
		{ EItemId::Shotgun, ShotgunViewModel, ShotgunAssets },
		{ EItemId::Sniper, SniperViewModel, SniperAssets },
	};
	ActiveViewModel = nullptr;
	for (const auto& [Id, Model, Assets] : Models)
	{
		const bool bSelected = DisplayedItem == Id;
		if (bShowHeld && bSelected) InitializeAnimatedViewModel(Model, Assets);
		if (!Model.Mesh) continue;
		Model.Mesh->SetVisibility(bShowHeld && bSelected);
		if (bSelected) ActiveViewModel = &Model;
	}
	const struct
	{
		FMeleeViewModel& Model;
		const FMeleeViewModelAssets& Assets;
	} MeleeModels[] = {
		{ KatanaViewModel, KatanaAssets }, { MacheteViewModel, MacheteAssets }, { AxeViewModel, AxeAssets },
	};
	ActiveMeleeViewModel = nullptr;
	for (const auto& [Model, Assets] : MeleeModels)
	{
		const bool bShow = bShowHeld && DisplayedItem == Assets.Item;
		if (bShow) InitializeMeleeViewModel(Model, Assets);
		if (!Model.Mesh) continue;
		Model.Mesh->SetVisibility(bShow);
		if (bShow) ActiveMeleeViewModel = &Model;
	}
	if (ViewModel)
	{
		const bool bHasVisual = bViewModelHasMesh || GetWeaponPlaceholderShape(DisplayedItem).Size.X > 0.0f;
		ViewModel->SetVisibility(bShowHeld && !ActiveViewModel && !ActiveMeleeViewModel && bHasVisual);
	}
}

void UWeaponFeelComponent::FActionPoseBlend::Begin(float Seconds)
{
	SourcePose = LastPose;
	Duration = Seconds;
}

float UWeaponFeelComponent::FActionPoseBlend::GetWeight(float Elapsed) const
{
	return Duration > Elapsed && SourcePose.GetNumBones() > 0 ? 1.0f - SmoothStep(Elapsed / Duration) : 0.0f;
}

void UWeaponFeelComponent::FActionPoseBlend::Apply(FCompactPose& Pose, float Weight)
{
	if (Weight > 0.0f && SourcePose.GetNumBones() == Pose.GetNumBones()) BlendPose(Pose, SourcePose, Weight);
	LastPose = Pose;
}

void UWeaponFeelComponent::UpdateAnimatedPose(FAnimatedViewModel& Model, float DeltaTime, bool bReloading, float ReloadProgress)
{
	const FAnimatedViewModelAssets& Assets = *Model.Assets;
	ViewModelFireTimeLeft = bReloading ? 0.0f : FMath::Max(0.0f, ViewModelFireTimeLeft - DeltaTime);
	const bool bFiring = ViewModelFireTimeLeft > 0.0f;
	const UAnimSequence* Sequence = bReloading ? Model.Reload : Model.Fire;
	const float Time = bReloading
		? FMath::Clamp(ReloadProgress, 0.0f, 1.0f) * Sequence->GetPlayLength()
		: (bFiring ? GetFirePoseTime(Assets, Assets.FireDuration - ViewModelFireTimeLeft,
			Sequence->GetPlayLength()) : 0.0f);
	if (ViewModelPoseSequence && Sequence != ViewModelPoseSequence && !bFiring)
	{
		// 장전이 중단되면 방금 그린 손과 탄창 자세에서 이어 간다.
		ActionPoseBlend.Begin(bReloading ? ReloadEnterBlendDuration : ReloadExitBlendDuration);
		GunPoseBlendElapsed = 0.0f;
	}
	else GunPoseBlendElapsed += DeltaTime;
	const float BlendWeight = ActionPoseBlend.GetWeight(GunPoseBlendElapsed);
	const float ShoveRemaining = Model.ShoveBones.IsEmpty() ? 0.0f : ShoveTime;
	const bool bPointing = PickupPointProgress > 0.0f;
	const FVector Sway = GetHeldItemSwayOffset();
	// 손끝은 카메라 중앙을 향하므로 무기의 흔들림·교체 위치를 매 프레임 보정한다.
	if (!bPointing && !bViewModelPosePointing && Sequence == ViewModelPoseSequence &&
		Time == ViewModelPoseTime && ShoveRemaining == ViewModelPoseShoveTime && Sway == ViewModelPoseSway &&
		BlendWeight == 0.0f && ViewModelPoseBlendWeight == 0.0f) return;

	FCompactPose Pose;
	const TArray<FBoneInfo>& Bones = Model.Mesh->GetBones();
	if (bReloading || bFiring) Sequence->GetAnimationPose(Time, Pose, Bones, false);
	else Pose = Model.ReadyPose;
	if (bFiring)
	{
		// 마지막 반동 프레임을 기본 자세에 맞춘다. 샷건은 펌프가 닫힌 뒤에만 섞인다.
		const float SettleDuration = FMath::Min(0.075f, Assets.FireDuration * 0.20f);
		if (ViewModelFireTimeLeft < SettleDuration)
			BlendPose(Pose, Model.ReadyPose, 1.0f - SmoothStep(ViewModelFireTimeLeft / SettleDuration));
	}
	ActionPoseBlend.Apply(Pose, BlendWeight);
	if (ShoveRemaining > 0.0f)
	{
		const float Progress = FMath::Clamp(1.0f - ShoveRemaining / ShoveDuration, 0.0f, 1.0f);
		const float Alpha = SmoothStep(FMath::Min(Progress / 0.18f, (1.0f - Progress) / 0.24f));
		FCompactPose ShovePose;
		Model.Shove->GetAnimationPose(Progress * Model.Shove->GetPlayLength(), ShovePose, Bones, false);
		// 밀치기에서 키를 기록한 본만 덮어, 진행 중인 장전의 탄창 위치를 유지한다.
		for (const int32 Index : Model.ShoveBones)
		{
			FTransform& Result = Pose[Index];
			const FTransform& Push = ShovePose[Index];
			Result.Location = FMath::Lerp(Result.Location, Push.Location, Alpha);
			Result.Rotation = FMath::Slerp(Result.Rotation, Push.Rotation, Alpha).Normalized();
			Result.Scale = FMath::Lerp(Result.Scale, Push.Scale, Alpha);
		}
	}
	// 메시 전체를 같은 방향으로 돌려 손과 총기의 파지를 유지한다. FOV 스케일을 적용하기 전에
	// 기본 자세의 총신을 중앙으로 향하게 하면 반동·장전은 그 기본 자세를 기준으로 재생된다.
	const FVector Direction = (FVector(Assets.AimDepth, 0.0f, 0.0f) - Assets.BarrelBase - Sway).GetSafeNormal();
	const FVector Axis = Model.ReadyBarrelDirection.Cross(Direction);
	const FQuat AimRotation = FQuat(Axis.X, Axis.Y, Axis.Z, 1.0f + Model.ReadyBarrelDirection.Dot(Direction)).Normalized();
	TransformPoseRoots(Pose, Bones, AimRotation, Assets.BarrelBase - AimRotation.RotateVector(Model.ReadyBarrelBase));
	BlendPickupPoint(Pose, *Model.Mesh);
	Model.Mesh->SetBoneSpaceTransforms(Pose);
	Model.Mesh->RefreshBoneTransformsNow();
	if (Muzzle && Muzzle->GetAttachParent() == Model.Mesh) Muzzle->MarkTransformDirty();
	ViewModelPoseSequence = Sequence;
	ViewModelPoseTime = Time;
	ViewModelPoseShoveTime = ShoveRemaining;
	ViewModelPoseSway = Sway;
	ViewModelPoseBlendWeight = BlendWeight;
	bViewModelPosePointing = bPointing;
}

float UWeaponFeelComponent::GetMeleeMoveTimeLeft() const
{
	const UWorld* World = GetWorld();
	return World && AnimatedMeleeItem == DisplayedItem ? FMath::Max(0.0f, MeleeMoveEndTime - World->GetTimeSeconds()) : 0.0f;
}

float UWeaponFeelComponent::GetMeleeStrikeProgress(float TimeLeft, float Recovery) const
{
	return 1.0f - FMath::Clamp((TimeLeft - Recovery) / MeleeStrikeDuration, 0.0f, 1.0f);
}

void UWeaponFeelComponent::UpdateMeleePose(float TimeLeft)
{
	if (!ActiveMeleeViewModel) return;
	const FMeleeViewModelAssets& Assets = *ActiveMeleeViewModel->Assets;
	const UAnimSequence* Sequence = ActiveMeleeViewModel->Clips[0];
	float Time = 0.0f;
	float BlendWeight = 0.0f;
	float ReadyWeight = 0.0f;
	FVector Offset = Assets.ReadyOffset;
	const bool bSwinging = TimeLeft > 0.0f;
	if (bSwinging)
	{
		Sequence = ActiveMeleeViewModel->Clips[static_cast<uint8>(MeleeMove)];
		const bool bHasFollowUp = MeleeCombo::HasFollowUp(AnimatedMeleeItem, MeleeMove);
		const float Recovery = bHasFollowUp ? MeleeCombo::RecoveryDuration : 0.0f;
		const float StrikeFraction = MeleeCombo::GetStrikeClipFraction(AnimatedMeleeItem, MeleeMove);
		const float StrikeProgress = GetMeleeStrikeProgress(TimeLeft, Recovery);
		const float RecoveryProgress = bHasFollowUp ? 1.0f - FMath::Min(1.0f, TimeLeft / Recovery) : 0.0f;
		BlendWeight = ActionPoseBlend.GetWeight(MeleeStrikeDuration * StrikeProgress);
		ReadyWeight = bHasFollowUp ? SmoothStep((RecoveryProgress - 0.60f) / 0.40f)
			: SmoothStep((StrikeProgress - 0.81f) / 0.19f);
		const bool bSecondary = MeleeMove == EMeleeMove::Secondary;
		const bool bAxe = AnimatedMeleeItem == EItemId::Axe;
		const float Impact = bSecondary ? 0.42f : MeleeCombo::GetImpactProgress(AnimatedMeleeItem, MeleeMove);
		const float PoseProgress = GetMeleeStrikePoseProgress(StrikeProgress, Impact, bAxe ? 0.60f : 0.45f);
		Time = Sequence->GetPlayLength() * (PoseProgress * StrikeFraction + SmoothStep(RecoveryProgress) * (1.0f - StrikeFraction));
		const float Extension = FMath::Min(StrikeProgress / Impact, (1.0f - StrikeProgress) / (1.0f - Impact));
		const float Reach = bAxe || bSecondary ? 0.055f : 0.035f;
		Offset = FMath::Lerp(Assets.ReadyOffset, FVector(Reach, 0.0f, Assets.StrikeLift), SmoothStep(Extension));
	}
	const bool bPointing = PickupPointProgress > 0.0f;
	if (!bPointing && !bViewModelPosePointing && ViewModelPoseSequence == Sequence && ViewModelPoseTime == Time &&
		BlendWeight == 0.0f && ViewModelPoseBlendWeight == 0.0f && !bSwinging) return;
	FCompactPose Pose;
	USkeletalMeshComponent* Mesh = ActiveMeleeViewModel->Mesh;
	const TArray<FBoneInfo>& Bones = Mesh->GetBones();
	if (bSwinging)
	{
		Sequence->GetAnimationPose(Time, Pose, Bones, false);
		TransformPoseRoots(Pose, Bones, FQuat::Identity(), Offset);
		if (ReadyWeight > 0.0f) BlendPose(Pose, ActiveMeleeViewModel->ReadyPose, ReadyWeight);
	}
	else Pose = ActiveMeleeViewModel->ReadyPose;
	ActionPoseBlend.Apply(Pose, BlendWeight);
	BlendPickupPoint(Pose, *Mesh);
	Mesh->SetBoneSpaceTransforms(Pose);
	Mesh->RefreshBoneTransformsNow();
	ViewModelPoseSequence = Sequence;
	ViewModelPoseTime = Time;
	ViewModelPoseShoveTime = 0.0f;
	ViewModelPoseBlendWeight = BlendWeight;
	bViewModelPosePointing = bPointing;
}

void UWeaponFeelComponent::ResetViewModelPose()
{
	ViewModelPoseSequence = nullptr;
	ViewModelPoseBlendWeight = 0.0f;
	GunPoseBlendElapsed = 0.0f;
	ActionPoseBlend = {};
}

void UWeaponFeelComponent::ApplyViewModelMesh(EItemId Id)
{
	if (DisplayedItem == AnimatedMeleeItem && Id != DisplayedItem) MeleeMoveEndTime = 0.0f;
	DisplayedItem = Id;
	bViewModelHasMesh = false;
	ViewModelFireTimeLeft = 0.0f;
	ResetViewModelPose();
	ShotSwayPauseTime = 0.0f;
	if (!ViewModel) return;

	const FItemDef& Def = GetItemDef(Id);
	if (Def.MeshPath && Def.MeshPath[0] != '\0')
	{
		if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(Def.MeshPath))
		{
			ViewModel->SetStaticMesh(Mesh);
			ViewModel->ClearOverrideMaterials();
			ViewModel->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
			bViewModelHasMesh = true;
			UpdateViewModelVisibility();
			return;
		}
	}

	const FWeaponPlaceholderShape& Shape = GetWeaponPlaceholderShape(Id);
	if (Shape.Size.X <= 0.0f)
	{
		UpdateViewModelVisibility();
		return;
	}

	ViewModel->SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Cube"));
	if (Shape.MaterialPath[0] != '\0')
	{
		if (UMaterialInterface* Material = UAssetManager::LoadMaterialAsset(Shape.MaterialPath))
			ViewModel->SetMaterial(0, Material);
	}
	ViewModel->SetRelativeScale3D(Shape.Size);
	UpdateViewModelVisibility();
}

void UWeaponFeelComponent::SetHeldItem(EItemId Id)
{
	// 꺼내는 소리는 실제로 바뀔 때만 (InitializePresentation이 같은 Id로 다시 부른다)
	if (Id != HeldItem && Id != EItemId::None) PlayCue(GetWeaponSounds(Id).Deploy, ESoundRange::Foley);
	if (Id != HeldItem) bShotgunPumpPending = false;
	HeldItem = Id;
	if (!ViewModel) return;

	// 사용 연출이 끝날 때까지 오른손에 보이던 물건을 유지한다.
	if (UseItemTime > 0.0f) return;

	// 빠르게 다시 고르면 내리고 있는 무기를 그대로 쓰고, 가장 최근 선택을 꺼낸다.
	if (bFirstPerson && CanAnimateWeaponSwap(DisplayedItem, Id))
		return;

	WeaponSwapDepth = 0.0f;
	ShowHeldItem();
	UpdateViewModelTransform();
}

void UWeaponFeelComponent::ShowHeldItem()
{
	ApplyViewModelMesh(HeldItem);
	KickBack = 0.0f;
	KickPitch = 0.0f;
	SwingTime = 0.0f;
	ReloadBlend = 0.0f;
	StaticReloadProgress = 0.0f;
	MedkitBlend = 0.0f;
	MedkitAnimTime = 0.0f;
}

void UWeaponFeelComponent::TickWeaponSwap(float DeltaTime)
{
	if (!bFirstPerson || UseItemTime > 0.0f ||
		(DisplayedItem == HeldItem && WeaponSwapDepth == 0.0f)) return;
	if (!CanAnimateWeaponSwap(DisplayedItem, HeldItem))
	{
		WeaponSwapDepth = 0.0f;
		ShowHeldItem();
		return;
	}

	const float Duration = FMath::Max(GameTuning::SlotSwitchTime, SMALL_NUMBER);
	if (DisplayedItem != HeldItem)
	{
		const float LowerDuration = Duration * WeaponSwapLowerFraction;
		const float LowerTimeLeft = (1.0f - WeaponSwapDepth) * LowerDuration;
		if (DeltaTime < LowerTimeLeft)
		{
			WeaponSwapDepth += DeltaTime / LowerDuration;
			return;
		}

		// 무기가 화면 아래에 도착하면 메시를 바꾸고, 남은 시간만큼 올린다.
		DeltaTime -= LowerTimeLeft;
		WeaponSwapDepth = 1.0f;
		ShowHeldItem();
	}

	const float RaiseDuration = Duration * (1.0f - WeaponSwapLowerFraction);
	WeaponSwapDepth = FMath::Max(0.0f, WeaponSwapDepth - DeltaTime / RaiseDuration);
}

void UWeaponFeelComponent::SetFirstPersonVisible(bool bVisible)
{
	if (bFirstPerson == bVisible) return;
	bFirstPerson = bVisible;
	if (!bVisible)
	{
		ViewModelFireTimeLeft = 0.0f;
		HeldItemSwayTime = 0.0f;
		HeldItemSwayWeight = 0.0f;
		bHasPreviousViewRotation = false;
		ViewTurnOffset = FVector::ZeroVector;
		IdleMotionTime = 0.0f;
		IdleMotionWeight = 0.0f;
		ResetViewModelPose();
		bHasInteractionFocus = false;
		PickupPointProgress = 0.0f;
		if (PickupArms) PickupArms->SetVisibility(false);
		WeaponSwapDepth = 0.0f;
		if (UseItemTime <= 0.0f && DisplayedItem != HeldItem) ShowHeldItem();
	}
	UpdateViewModelVisibility();
	UpdateViewModelTransform();
}

void UWeaponFeelComponent::TickHeldItemMotion(float DeltaTime, float Speed, bool bHandsBusy)
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const UCameraComponent* Camera = Survivor ? Survivor->GetCamera() : nullptr;
	if (!bFirstPerson || !Camera || DeltaTime <= 0.0f) return;

	const float Step = 1.0f - std::exp(-HeldItemSwayBlendSpeed * DeltaTime);
	const float FreeMotion = bHandsBusy ? 0.18f : 1.0f;
	const float SpeedRatio = FMath::Clamp(Speed / HeldItemSwayReferenceSpeed, 0.0f, 1.8f);
	const float GaitTarget = Speed > HeldItemSwayMinSpeed ? FMath::Min(SpeedRatio, 1.25f) * FreeMotion : 0.0f;
	HeldItemSwayWeight = FMath::Lerp(HeldItemSwayWeight, GaitTarget, Step);
	if (Speed > HeldItemSwayMinSpeed)
		HeldItemSwayTime = std::fmod(HeldItemSwayTime + DeltaTime * SpeedRatio, HeldItemSwayPeriod);
	else if (HeldItemSwayWeight < 0.001f)
	{
		HeldItemSwayWeight = 0.0f;
		HeldItemSwayTime = 0.0f;
	}

	const FRotator Rotation = Camera->GetWorldRotation();
	FVector TurnTarget = FVector::ZeroVector;
	if (bHasPreviousViewRotation)
	{
		const float Seconds = FMath::Max(DeltaTime, 1.0f / 240.0f);
		const float YawSpeed = FMath::NormalizeAxis(Rotation.Yaw - PreviousViewRotation.Yaw) / Seconds;
		const float PitchSpeed = FMath::NormalizeAxis(Rotation.Pitch - PreviousViewRotation.Pitch) / Seconds;
		TurnTarget.Y = -FMath::Clamp(YawSpeed * 0.00010f, -0.026f, 0.026f) * FreeMotion;
		TurnTarget.Z = FMath::Clamp(PitchSpeed * 0.00008f, -0.018f, 0.018f) * FreeMotion;
	}
	PreviousViewRotation = Rotation;
	bHasPreviousViewRotation = true;
	ViewTurnOffset = FMath::Lerp(ViewTurnOffset, TurnTarget, Step);
	if (ViewTurnOffset.SizeSquared() < 0.00000001f) ViewTurnOffset = FVector::ZeroVector;

	IdleMotionTime = std::fmod(IdleMotionTime + DeltaTime, BreathingPeriod);
	IdleMotionWeight = FMath::Lerp(IdleMotionWeight, FreeMotion * (1.0f - FMath::Min(SpeedRatio, 1.0f)), Step);
}

FVector UWeaponFeelComponent::GetHeldItemSwayOffset() const
{
	const float Phase = HeldItemSwayTime * (2.0f * PI / HeldItemSwayPeriod);
	const float Side = -std::cos(Phase);
	const FVector Bob(0.0f, HeldItemSwayHalfWidth * Side, HeldItemSwayDepth * (Side * Side - 1.0f));
	const FItemDef& Def = GetItemDef(DisplayedItem);
	if (!Def.IsGun() && !Def.IsMelee()) return Bob * HeldItemSwayWeight;

	const float Breath = 2.0f * PI * IdleMotionTime / BreathingPeriod;
	const FVector Idle(0.0015f * std::cos(Breath), 0.0015f * std::sin(Breath), 0.0035f * std::sin(Breath));
	const FVector Gait = Bob + FVector(0.004f * std::sin(2.0f * Phase), 0.0f, 0.0f);
	const FVector Crouch(-0.018f, -0.004f, 0.016f);
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const float CrouchBlend = Survivor ? Survivor->GetCrouchBlend() : 0.0f;
	return (Gait * HeldItemSwayWeight + Idle * IdleMotionWeight + ViewTurnOffset + Crouch * CrouchBlend)
		* GetWeaponMotionScale(DisplayedItem);
}

void UWeaponFeelComponent::UpdateFirstPersonFieldOfView()
{
	if (!FirstPersonRoot) return;
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const UCameraComponent* Camera = Survivor ? Survivor->GetCamera() : nullptr;
	if (!Camera) return;
	// 원근 투영에서 화면 위치는 (옆 거리 / 앞 거리) / tan(FOV/2)이다.
	// 카메라 원점 기준으로 옆 축(Y·Z)만 k배 늘리면 카메라 FOV로 그려도 FirstPersonFieldOfView로 그린 것과 같은 화면이 된다.
	const float CameraHalf = FMath::DegreesToRadians(FMath::Clamp(Camera->GetFieldOfView(), 1.0f, 170.0f)) * 0.5f;
	const float FirstPersonHalf = FMath::DegreesToRadians(FirstPersonFieldOfView) * 0.5f;
	const float Scale = std::tan(CameraHalf) / std::tan(FirstPersonHalf);
	FirstPersonRoot->SetRelativeScale3D(FVector(1.0f, Scale, Scale));
}

void UWeaponFeelComponent::UpdateViewModelTransform()
{
	const float Swap = SmoothStep(WeaponSwapDepth);
	FVector Offset = GetHeldItemSwayOffset() + FVector(-0.10f, 0.065f, -WeaponSwapDrop) * Swap;
	if (ActiveMeleeViewModel)
	{
		const FRotator Tilt(0.0f, 0.0f, -72.0f * ViewTurnOffset.Y - 9.0f * Swap);
		const FVector PivotOffset = ViewModelShovePivot - Tilt.Quaternion().RotateVector(ViewModelShovePivot);
		ActiveMeleeViewModel->Mesh->SetRelativeLocationAndRotation(Offset + PivotOffset, Tilt);
		return;
	}
	if (ActiveViewModel && !ActiveViewModel->ShoveBones.IsEmpty())
	{
		ActiveViewModel->Mesh->SetRelativeLocation(Offset);
		return;
	}
	FVector ShovePos;
	FRotator ShoveRot;
	ComputeShoveOffset(1.0f - ShoveTime / ShoveDuration, ShovePos, ShoveRot);
	if (ActiveViewModel)
	{
		// 팔 메시의 잘린 소매 끝이 화면 안으로 들어오지 않도록 낮고 짧게 민다.
		const FVector Push(ShovePos.X * 0.43f, ShovePos.Y * 0.20f, -ShovePos.Z * 0.90f);
		const FRotator Tilt(0.0f, ShoveRot.Yaw * 0.20f, ShoveRot.Roll * 0.13f);
		const FVector PivotOffset = ViewModelShovePivot - Tilt.Quaternion().RotateVector(ViewModelShovePivot);
		ActiveViewModel->Mesh->SetRelativeLocationAndRotation(Offset + Push + PivotOffset, Tilt);
		return;
	}
	if (!ViewModel) return;
	const bool bGun = GetItemDef(DisplayedItem).IsGun();
	if (bGun) Offset.Y += FallbackGunRightOffset;

	FVector BasePos;
	FRotator BaseRot;
	if (bViewModelHasMesh)
	{
		GetViewModelBasePose(DisplayedItem, BasePos, BaseRot);
	}
	else
	{
		const FWeaponPlaceholderShape& Shape = GetWeaponPlaceholderShape(DisplayedItem);
		BasePos = FVector(ViewModelNear + Shape.Size.X * 0.5f, ViewModelRight, ViewModelDown);
		BaseRot = FRotator(Shape.PitchDeg, 0.0f, 0.0f);
	}

	FVector OffsetPos(-KickBack, 0.0f, 0.0f);
	FRotator OffsetRot(KickPitch, 0.0f, 0.0f);

	// 1) 진통제·아드레날린 즉시 사용 연출
	if (UseItemTime > 0.0f && UsingItemId != EItemId::None)
	{
		const float T = 1.0f - UseItemTime / UseItemDuration;
		FVector UsePos;
		FRotator UseRot;
		ComputeInstantUseOffset(UsingItemId, T, UsePos, UseRot);
		OffsetPos += UsePos;
		OffsetRot = OffsetRot + UseRot;
	}
	else
	{
		// 2) 근접 휘두르기
		if (const float TimeLeft = GetMeleeMoveTimeLeft(); TimeLeft > 0.0f)
		{
			const float Recovery = MeleeCombo::HasFollowUp(DisplayedItem, MeleeMove) ? MeleeCombo::RecoveryDuration : 0.0f;
			const float Progress = GetMeleeStrikeProgress(TimeLeft, Recovery);
			FVector SwingPos;
			FRotator SwingRot;
			if (MeleeMove == EMeleeMove::Secondary)
			{
				ComputeShoveOffset(Progress, SwingPos, SwingRot);
				if (DisplayedItem == EItemId::Katana)
				{
					SwingPos.Y *= 0.45f;
					SwingRot = FRotator(-16.0f * SwingPos.X / 0.22f, 0.0f, 0.0f);
				}
			}
			else
			{
				const FSwingStyle& Style = GetSwingStyle(DisplayedItem);
				const float Impact = MeleeCombo::GetImpactProgress(DisplayedItem, MeleeMove);
				const float Phase = Progress < Impact ? Style.StrikeEnd * (Progress / Impact)
					: FMath::Lerp(Style.StrikeEnd, 1.0f, (Progress - Impact) / (1.0f - Impact));
				ComputeSwingOffset(Phase, Style, MeleeMove == EMeleeMove::Slash2, SwingPos, SwingRot);
			}
			OffsetPos += SwingPos;
			OffsetRot = OffsetRot + SwingRot;
		}
		else if (SwingTime > 0.0f && SwingWeapon == DisplayedItem)
		{
			const FSwingStyle& Style = GetSwingStyle(SwingWeapon);
			const float T = FMath::Clamp(1.0f - SwingTime / Style.Duration, 0.0f, 1.0f);
			FVector SwingPos;
			FRotator SwingRot;
			ComputeSwingOffset(T, Style, bSwingLeftToRight, SwingPos, SwingRot);
			OffsetPos += SwingPos;
			OffsetRot = OffsetRot + SwingRot;
		}

		// 3) 재장전 (무기별 재장전 진행도에 동기화)
		if (ReloadBlend > 0.001f && bGun)
		{
			FVector ReloadPos;
			FRotator ReloadRot;
			ComputeReloadOffset(StaticReloadProgress, ReloadPos, ReloadRot);
			OffsetPos += ReloadPos * ReloadBlend;
			OffsetRot = OffsetRot + ReloadRot * ReloadBlend;
		}

		// 4) 체력 회복 키트 5초 사용
		if (MedkitBlend > 0.001f)
		{
			FVector MedPos;
			FRotator MedRot;
			ComputeMedkitOffset(MedkitAnimTime, MedPos, MedRot);
			OffsetPos += MedPos * MedkitBlend;
			OffsetRot = OffsetRot + MedRot * MedkitBlend;
		}
	}

	// 우클릭 밀치기는 재장전 자세에도 더해진다.
	ViewModel->SetRelativeLocationAndRotation(BasePos + (OffsetPos + ShovePos) + Offset,
		BaseRot + (OffsetRot + ShoveRot));
}

void UWeaponFeelComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	ASurvivorCharacter* Survivor = GetSurvivor();

	const float Recover = std::exp(-KickRecoverSpeed * DeltaTime);
	KickBack *= Recover;
	KickPitch *= Recover;
	SwingTime = FMath::Max(0.0f, SwingTime - DeltaTime);
	ShoveTime = FMath::Max(0.0f, ShoveTime - DeltaTime);
	ShotSwayPauseTime = FMath::Max(0.0f, ShotSwayPauseTime - DeltaTime);
	const float PreviousShotTime = TimeSinceShot;
	TimeSinceShot += DeltaTime;

	// 진통제·아드레날린 즉시 사용 연출이 끝나면 대기 중이던 실제 슬롯 무기로 전환한다
	if (UseItemTime > 0.0f)
	{
		UseItemTime = FMath::Max(0.0f, UseItemTime - DeltaTime);
		if (UseItemTime <= 0.0f)
		{
			UsingItemId = EItemId::None;
			if (DisplayedItem != HeldItem)
				ApplyViewModelMesh(HeldItem);
		}
	}
	TickWeaponSwap(DeltaTime);

	UWeaponComponent* WeaponComp = Survivor ? Survivor->GetWeapon() : nullptr;
	UInteractionComponent* InteractComp = Survivor ? Survivor->GetInteraction() : nullptr;

	// 재장전 자세 블렌드 갱신
	const bool bReloading = (UseItemTime <= 0.0f) && DisplayedItem == HeldItem && WeaponComp && WeaponComp->IsReloading();
	if (bReloading) bShotgunPumpPending = false;
	const bool bPumpBack = bShotgunPumpPending && PreviousShotTime < ShotgunPumpBackTime && TimeSinceShot >= ShotgunPumpBackTime;
	if (bShotgunPumpPending)
	{
		const FWeaponSounds& Sounds = GetWeaponSounds(EItemId::Shotgun);
		if (bPumpBack) PlayCue(Sounds.PumpBack, ESoundRange::Foley);
		if (TimeSinceShot >= ShotgunPumpForwardTime)
		{
			PlayCue(Sounds.PumpForward, ESoundRange::Foley);
			bShotgunPumpPending = false;
		}
	}
	const float ReloadTarget = bReloading ? 1.0f : 0.0f;
	ReloadBlend += (ReloadTarget - ReloadBlend) * (1.0f - std::exp(-PoseBlendSpeed * DeltaTime));
	if (bReloading) StaticReloadProgress = FMath::Clamp(WeaponComp->GetReloadProgress(), 0.0f, 1.0f);

	// 체력 회복 키트 사용 자세 블렌드 갱신
	const bool bUsingMedkit = (UseItemTime <= 0.0f) && (DisplayedItem == EItemId::Medkit) && InteractComp && InteractComp->IsBusy();
	const float MedkitTarget = bUsingMedkit ? 1.0f : 0.0f;
	MedkitBlend += (MedkitTarget - MedkitBlend) * FMath::Min(1.0f, PoseBlendSpeed * DeltaTime);
	if (bUsingMedkit) MedkitAnimTime += DeltaTime;
	else if (MedkitBlend < 0.01f) MedkitAnimTime = 0.0f;

	if (RecoilDebt > 0.0f && TimeSinceShot >= RecoilRecoverDelay)
	{
		const float Step = FMath::Min(RecoilDebt, RecoilRecoverSpeed * DeltaTime);
		RecoilDebt -= Step;
		if (APlayerController* PC = Survivor ? Survivor->GetController() : nullptr)
			PC->ControlRotation.Pitch = FMath::Clamp(PC->ControlRotation.Pitch + Step, -89.9f, 89.9f);
	}

	UpdateViewModelVisibility();
	const float MeleeMoveTimeLeft = GetMeleeMoveTimeLeft();
	const bool bHandsBusy = bReloading || MeleeMoveTimeLeft > 0.0f || SwingTime > 0.0f || ShoveTime > 0.0f ||
		UseItemTime > 0.0f || ShotSwayPauseTime > 0.0f || ViewModelFireTimeLeft > 0.0f || WeaponSwapDepth > 0.0f;
	TickPickupPoint(DeltaTime, bHandsBusy);
	const UWorld* World = GetWorld();
	const FVector Velocity = Survivor ? Survivor->GetVelocity() : FVector::ZeroVector;
	const bool bNetClient = World && World->IsNetClient();
	const float HorizontalSpeedSquared = bNetClient
		? ReplicatedMoveSpeed * ReplicatedMoveSpeed
		: Velocity.X * Velocity.X + Velocity.Y * Velocity.Y;
	if (Survivor)
	{
		const UCharacterMovementComponent* Movement = Survivor->GetCharacterMovement();
		const bool bIsGrounded = bNetClient ? !bReplicatedFalling : Movement && Movement->IsMovingOnGround();
		TickFootsteps(*Survivor, bIsGrounded, std::sqrt(HorizontalSpeedSquared), DeltaTime);
	}

	const bool bSway = bFirstPerson && !bHandsBusy && DisplayedItem != EItemId::None &&
		HorizontalSpeedSquared > HeldItemSwayMinSpeed * HeldItemSwayMinSpeed;
	const float SwayBlendStep = DeltaTime * HeldItemSwayBlendSpeed;
	if (bSway)
	{
		HeldItemSwayWeight = FMath::Min(1.0f, HeldItemSwayWeight + SwayBlendStep);
		const float SwayRate = std::sqrt(HorizontalSpeedSquared) / HeldItemSwayReferenceSpeed;
		HeldItemSwayTime = std::fmod(HeldItemSwayTime + DeltaTime * SwayRate, HeldItemSwayPeriod);
	}
	else
	{
		HeldItemSwayWeight = FMath::Max(0.0f, HeldItemSwayWeight - SwayBlendStep);
		if (HeldItemSwayWeight == 0.0f) HeldItemSwayTime = 0.0f;
	}
	const float HorizontalSpeed = World && World->IsNetClient() ? ReplicatedMoveSpeed : FVector(Velocity.X, Velocity.Y, 0.0f).Size();
	TickHeldItemMotion(DeltaTime, HorizontalSpeed, bHandsBusy);

	TickSounds();
	UpdateFirstPersonFieldOfView();
	UpdateViewModelTransform();
	UpdateMeleePose(MeleeMoveTimeLeft);
	if (bFirstPerson && ActiveViewModel)
	{
		float ReloadProgress = StaticReloadProgress;
		if (bReloading && ActiveViewModel == &ShotgunViewModel)
			ReloadProgress = GetShotgunReloadPoseProgress(ReloadProgress, WeaponComp->GetShotgunReloadShellCount());
		UpdateAnimatedPose(*ActiveViewModel, DeltaTime, bReloading, ReloadProgress);
	}
	// 펌프를 뒤로 당기는 소리와 같은 프레임의 배출구 위치를 쓴다.
	if (bPumpBack) EjectCase(EItemId::Shotgun);
	UpdatePickupArms();
}

void UWeaponFeelComponent::TickClientPresentation(float DeltaTime)
{
	TickComponent(DeltaTime);
	if (Muzzle) Muzzle->TickComponent(DeltaTime);
	if (EjectedCases) EjectedCases->TickComponent(DeltaTime);
	for (UParticleSystemComponent* Comp : SparkPool) Comp->TickComponent(DeltaTime);
	for (UParticleSystemComponent* Comp : BloodPool) Comp->TickComponent(DeltaTime);
}

void UWeaponFeelComponent::OnGunFired(const FItemDef& Def)
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World) return;
	EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::Gunshot, Def.Id);
	const FGunFeel Feel = GetGunFeel(Def.Id);
	// 같은 슬롯에서 총을 주워 바꿨을 때는 발사가 교체 연출보다 먼저 들어올 수 있다.
	if (bFirstPerson && UseItemTime <= 0.0f && Def.Id == HeldItem &&
		(DisplayedItem != HeldItem || WeaponSwapDepth > 0.0f))
	{
		WeaponSwapDepth = 0.0f;
		if (DisplayedItem != HeldItem) ShowHeldItem();
	}

	// 반동: 시점을 위로 (Pitch가 작을수록 위), 좌우로 조금 흔든다
	if (APlayerController* PC = Survivor->GetController(); PC && World->HasAuthority())
	{
		FRandomStream& Random = GetFeelRandom();
		PC->ControlRotation.Pitch = FMath::Clamp(PC->ControlRotation.Pitch - Feel.CameraKickDeg, -89.9f, 89.9f);
		const float YawKick = Random.FRandRange(-0.3f, 0.3f) * Feel.CameraKickDeg;
		PC->ControlRotation.Yaw += YawKick;
		if (World->IsNetServer()) Survivor->AddControllerYawInput(YawKick);
		RecoilDebt += Feel.CameraKickDeg * RecoilRecoverRatio;
	}
	TimeSinceShot = 0.0f;
	bShotgunPumpPending = Def.Id == EItemId::Shotgun;
	KickBack = Feel.ViewKickBack;
	KickPitch = -Feel.CameraKickDeg * 2.0f;   // 뷰모델 총구가 들린다

	const bool bAnimatedShot = bFirstPerson && ActiveViewModel && Def.Id == DisplayedItem;
	ShotSwayPauseTime = bAnimatedShot ? 0.0f : ProceduralShotSwayPause;
	PickupPointProgress = 0.0f;
	if (bAnimatedShot) ShoveTime = 0.0f;
	if (bFirstPerson) UpdateViewModelTransform();
	if (bAnimatedShot)
	{
		// 연사나 장전 취소 직후에는 직전 자세에서 반동 키까지 이어 붙인다.
		ActionPoseBlend.Begin(ActiveViewModel->Assets->FireKickTime);
		GunPoseBlendElapsed = 0.0f;
		ViewModelFireTimeLeft = ActiveViewModel->Assets->FireDuration;
		UpdateAnimatedPose(*ActiveViewModel, 0.0f, false, 0.0f);
	}
	if (Def.IsGun() && Def.Id != EItemId::Shotgun) EjectCase(Def.Id);

	// 총구 화염: 뷰모델 앞끝
	const UWeaponComponent* Weapon = Survivor->GetWeapon();
	if (Muzzle && !(bFirstPerson && Weapon && Weapon->IsAiming()))
	{
		const float Length = GetWeaponPlaceholderShape(Def.Id).Size.X;
		if (bAnimatedShot)
		{
			Muzzle->SetupAttachmentToSocket(ActiveViewModel->Mesh, ViewModelWeaponBone, EAttachmentRule::KeepRelative);
			Muzzle->SetRelativeLocation(ActiveViewModel->Assets->MuzzleOffset);
		}
		else if (bFirstPerson)
		{
			Muzzle->SetupAttachment(FirstPersonRoot ? FirstPersonRoot : static_cast<USceneComponent*>(Survivor->GetCamera()), EAttachmentRule::KeepRelative);
			Muzzle->SetRelativeLocation(FVector(ViewModelNear + Length + 0.03f,
				ViewModelRight + FallbackGunRightOffset, ViewModelDown + 0.03f));
		}
		else if (UStaticMeshComponent* GunMesh = Survivor->GetWeaponMesh())
		{
			Muzzle->SetupAttachment(nullptr, EAttachmentRule::KeepWorld);
			const FVector Barrel = GunMesh->GetWorldRotation().Quaternion().GetForwardVector();
			Muzzle->SetWorldLocation(GunMesh->GetWorldLocation() + Barrel * (Length * 0.5f), false);
		}
		Muzzle->SetVisibility(true);
		Muzzle->ActivateSystem(true);
	}

	// 총소리: 연사할 때 똑같은 소리가 기계적으로 반복되지 않게 피치를 조금씩 흔든다 (원작 PITCH_NORM 범위와 비슷)
	const FWeaponSoundCue& FireCue = GetWeaponSounds(Def.Id).Fire;
	if (FireCue.IsSet())
	{
		PlayCue(FireCue, ESoundRange::Gunshot, 0.03f);
	}
	else
	{
		FWeaponSoundCue Fallback;
		Fallback.Paths[0] = GunSound;
		PlayCue(Fallback, ESoundRange::Gunshot);
	}
}

void UWeaponFeelComponent::EjectCase(EItemId Item)
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	if (!EjectedCases || !Survivor) return;
	const bool bShotgun = Item == EItemId::Shotgun;
	// EjectedCases.particle 순서: 일반 탄피, 샷건 탄피.
	const int32 EmitterIndex = bShotgun ? 1 : 0;
	const auto& Emitters = EjectedCases->GetEmitterInstances();
	if (Emitters.Num() != 2) return;

	const UCameraComponent* Camera = Survivor->GetCamera();
	const UWeaponComponent* Weapon = Survivor->GetWeapon();
	const bool bUseViewModel = bFirstPerson && Camera && (!Weapon || !Weapon->IsAiming());
	const float Yaw = bUseViewModel ? Camera->GetWorldRotation().Yaw : Survivor->GetActorRotation().Yaw;
	const FQuat Heading = FRotator(0.0f, Yaw, 0.0f).Quaternion();
	FVector Location;
	if (bUseViewModel && ActiveViewModel && DisplayedItem == Item)
	{
		const FMatrix Port = ActiveViewModel->Mesh->GetSocketWorldMatrix(ViewModelWeaponBone);
		Location = Port.TransformPosition(ActiveViewModel->Assets->EjectionOffset);
	}
	else
	{
		const UStaticMeshComponent* Mesh = bUseViewModel ? ViewModel : Survivor->GetWeaponMesh();
		if (!Mesh) return;
		const FQuat Rotation = Mesh->GetWorldRotation().Quaternion();
		const float ReceiverOffset = bUseViewModel && !bViewModelHasMesh ? 0.0f : GetWeaponPlaceholderShape(Item).Size.X * 0.24f;
		Location = Mesh->GetWorldLocation() + Rotation.RotateVector(FVector(ReceiverOffset, 0.032f, 0.050f));
	}

	// 이전 탄피는 월드에서 수명이 끝날 때까지 남겨 두고 새 탄피 한 개를 보탠다.
	const FVector LaunchVelocity = Heading.RotateVector(bShotgun ? FVector(0.48f, 0.90f, 2.05f) : FVector(0.40f, 1.12f, 1.62f));
	Emitters[EmitterIndex]->ForceSpawn(1, Location, LaunchVelocity);
}

void UWeaponFeelComponent::OnBulletImpact(const FVector& Location, bool bFlesh)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, bFlesh ? EEscapeEffect::FleshImpact : EEscapeEffect::Impact,
			EItemId::None, Location);
	if (bFlesh) PlayPooled(BloodPool, NextBlood, Location);
	else PlayPooled(SparkPool, NextSpark, Location);
}

void UWeaponFeelComponent::OnMeleeSwing(EItemId Id)
{
	PickupPointProgress = 0.0f;
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::Melee, Id);
	bSwingLeftToRight = !bSwingLeftToRight;
	SwingWeapon = Id;
	SwingTime = GetSwingStyle(Id).Duration;
	PlayCue(GetWeaponSounds(Id).Swing, ESoundRange::Foley, 0.05f);
}

void UWeaponFeelComponent::OnMeleeComboMove(EItemId Item, EMeleeMove Move, float Duration)
{
	const UWorld* World = GetWorld();
	if (!World || !MeleeCombo::SupportsMove(Item, Move) || Duration <= 0.0f) return;
	if (bFirstPerson && UseItemTime <= 0.0f && Item == HeldItem &&
		(DisplayedItem != HeldItem || WeaponSwapDepth > 0.0f))
	{
		WeaponSwapDepth = 0.0f;
		if (DisplayedItem != HeldItem) ShowHeldItem();
		UpdateViewModelTransform();
	}
	PickupPointProgress = 0.0f;
	if (ASurvivorCharacter* Survivor = GetSurvivor()) EscapeNetwork::EmitMeleeComboMove(*Survivor, Item, Move, Duration);
	AnimatedMeleeItem = Item;
	MeleeMove = Move;
	MeleeStrikeDuration = Duration;
	const float MoveDuration = Duration + (MeleeCombo::HasFollowUp(Item, Move) ? MeleeCombo::RecoveryDuration : 0.0f);
	MeleeMoveEndTime = World->GetTimeSeconds() + MoveDuration;
	if (ActiveMeleeViewModel && Item == DisplayedItem)
		ActionPoseBlend.Begin(FMath::Min(MeleeEnterBlendDuration, Duration * 0.20f));
	UpdateMeleePose(Item == DisplayedItem ? MoveDuration : 0.0f);
	const bool bShove = Item != EItemId::Katana && Move == EMeleeMove::Secondary;
	PlayCue(bShove ? GetShoveSounds().Swing : GetWeaponSounds(Item).Swing, ESoundRange::Foley, 0.05f);
}

void UWeaponFeelComponent::OnMeleeHit(EItemId Id, const FVector& Location)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::MeleeHit, Id, Location);
	// 맞은 자리에서 나는 소리다. 내가 휘둘렀으면 바로 앞이라 2D와 차이가 없다
	PlayCueAt(GetWeaponSounds(Id).HitFlesh, ESoundRange::Foley, Location);
}

void UWeaponFeelComponent::OnDryFire(EItemId Id)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::DryFire, Id);
	PlayCue(GetWeaponSounds(Id).DryFire, ESoundRange::Foley);
}

void UWeaponFeelComponent::OnShove()
{
	PickupPointProgress = 0.0f;
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::Shove);
	ShoveTime = ShoveDuration;
	PlayCue(GetShoveSounds().Swing, ESoundRange::Foley, 0.05f);   // 원작 pitch 95~105
}

void UWeaponFeelComponent::OnShoveHit(const FVector& Location)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::ShoveHit, EItemId::None, Location);
	PlayCueAt(GetShoveSounds().Hit, ESoundRange::Foley, Location);
}

void UWeaponFeelComponent::OnItemPickedUp(EItemId Id)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::Pickup, Id);
	PlayCue(GetPickupSound(), ESoundRange::Foley);
}

void UWeaponFeelComponent::OnItemUsed(EItemId Id)
{
	if (Id != EItemId::Pills && Id != EItemId::Adrenaline) return;
	PickupPointProgress = 0.0f;

	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::UseItem, Id);

	PlayCue(GetWeaponSounds(Id).Use, ESoundRange::Foley);
	UsingItemId = Id;
	UseItemTime = UseItemDuration;
	WeaponSwapDepth = 0.0f;
	ApplyViewModelMesh(Id);
	UpdateViewModelTransform();
}

void UWeaponFeelComponent::PlayPooled(TArray<UParticleSystemComponent*>& Pool, int32& NextIndex, const FVector& Location)
{
	if (Pool.IsEmpty()) return;
	UParticleSystemComponent* Comp = Pool[NextIndex];
	NextIndex = (NextIndex + 1) % Pool.Num();
	Comp->SetWorldLocation(Location, false);
	Comp->SetVisibility(true);
	Comp->ActivateSystem(true);
}

bool UWeaponFeelComponent::IsLocallyViewed() const
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	APlayerController* PC = Survivor ? Survivor->GetController() : nullptr;
	return PC && PC->IsLocalController();
}

void UWeaponFeelComponent::TickFootsteps(const ASurvivorCharacter& Survivor, bool bIsGrounded, float Speed, float DeltaTime)
{
	if (!bIsGrounded || Survivor.GetLifeState() != ELifeState::Alive || Speed < 0.2f)
	{
		FootstepProgress = 0.5f;
		return;
	}

	// 지상 이동 거리로 발소리 간격을 맞춘다. 앉아서 이동할 때는 보폭과 볼륨을 줄인다.
	const bool bCrouching = Survivor.IsCrouching();
	const float StepDistance = bCrouching ? 0.9f : 1.8f;
	FootstepProgress += Speed * DeltaTime / StepDistance;
	if (FootstepProgress < 1.0f) return;
	FootstepProgress = std::fmod(FootstepProgress, 1.0f);

	static const FWeaponSoundCue Footstep{
		.Paths = {
			"Sounds/Player/Footsteps/concrete1.wav", "Sounds/Player/Footsteps/concrete2.wav",
			"Sounds/Player/Footsteps/concrete3.wav", "Sounds/Player/Footsteps/concrete4.wav",
		},
		.Volume = 0.48f,
	};
	FWeaponSoundCue Cue = Footstep;
	if (bCrouching) Cue.Volume *= 0.6f;
	PlayCue(Cue, ESoundRange::Foley);
}

void UWeaponFeelComponent::OnZombieMeleeHit()
{
	static const FWeaponSoundCue Hit{
		.Paths = {
			"Sounds/Zombies/Melee/hit_punch_01.wav", "Sounds/Zombies/Melee/hit_punch_02.wav",
			"Sounds/Zombies/Melee/hit_punch_03.wav", "Sounds/Zombies/Melee/hit_punch_04.wav",
		},
		.Volume = 0.8f,
	};
	PlayCue(Hit, ESoundRange::Foley);
}

void UWeaponFeelComponent::PlayCue(const FWeaponSoundCue& Cue, ESoundRange Range, float PitchJitter)
{
	if (!Cue.IsSet()) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World || !World->IsGameWorld()) return;

	if (IsLocallyViewed())
	{
		FRandomStream& Random = GetFeelRandom();
		USoundWave* Sound = UAssetManager::Get().LoadSound(Cue.Paths[Random.RandRange(0, Cue.Num() - 1)]);
		if (!Sound) return;
		const float Pitch = PitchJitter > 0.0f ? Random.FRandRange(1.0f - PitchJitter, 1.0f + PitchJitter) : 1.0f;
		UGameplayStatics::PlaySound2D(World, Sound, Cue.Volume, Pitch, 0.0f, false);
		return;
	}
	PlayCueAt(Cue, Range, Survivor->GetActorLocation());
}

void UWeaponFeelComponent::PlayCueAt(const FWeaponSoundCue& Cue, ESoundRange Range, const FVector& Location)
{
	if (!Cue.IsSet()) return;
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	FRandomStream& Random = GetFeelRandom();
	USoundWave* Sound = UAssetManager::Get().LoadSound(Cue.Paths[Random.RandRange(0, Cue.Num() - 1)]);
	if (!Sound) return;

	FSoundAttenuationSettings Attenuation;
	Attenuation.InnerRadius = Range == ESoundRange::Gunshot ? GunshotInnerRadius : FoleyInnerRadius;
	Attenuation.FalloffDistance = Range == ESoundRange::Gunshot ? GunshotFalloff : FoleyFalloff;
	UGameplayStatics::PlaySoundAtLocation(World, Sound, Location, Cue.Volume, 1.0f, 0.0f, &Attenuation);
}

void UWeaponFeelComponent::TickSounds()
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWeaponComponent* WeaponComp = Survivor ? Survivor->GetWeapon() : nullptr;
	if (!WeaponComp) return;

	// 1) 재장전: 진행도가 큐 지점을 지나는 프레임에 소리를 낸다 (UE의 재장전 몽타주 AnimNotify_PlaySound).
	//    클라이언트는 진행도를 패킷으로 띄엄띄엄 받으므로 "정확히 그 값"이 아니라 "지나갔는지"로 본다.
	const bool bReloading = WeaponComp->IsReloading();
	const float CurrentProgress = bReloading ? WeaponComp->GetReloadProgress() : -1.0f;
	if (bReloading && (CurrentProgress < LastReloadProgress || LastReloadProgress < 0.0f || HeldItem != ReloadSoundItem))
	{
		ReloadSoundItem = HeldItem;
		LastReloadProgress = -1.0f;
	}
	const bool bShotgunReload = ReloadSoundItem == EItemId::Shotgun;
	const int32 ShellCount = WeaponComp->GetShotgunReloadShellCount();
	const bool bCompleted = bShotgunReload ? HeldItem == EItemId::Shotgun && ShellCount > 0
		: LastReloadProgress >= ReloadFinishThreshold;
	const float Progress = bReloading ? CurrentProgress : (bCompleted ? 1.0f : -1.0f);
	if (LastReloadProgress >= 0.0f || bReloading)
	{
		const float From = FMath::Max(LastReloadProgress, 0.0f);
		const int32 CueCount = bShotgunReload ? ShellCount : 1;
		const float ShotgunDuration = ShotgunReloadTiming::GetDuration(ShellCount);
		for (const FReloadSoundCue& Step : GetWeaponSounds(ReloadSoundItem).Reload)
		{
			if (!Step.Cue.IsSet()) break;
			for (int32 Index = 0; Index < CueCount; ++Index)
			{
				const float CueProgress = bShotgunReload
					? (Step.Progress * ShotgunReloadTiming::ClipDuration + Index * ShotgunReloadTiming::LoopDuration) / ShotgunDuration
					: Step.Progress;
				const bool bCrossed = (LastReloadProgress < 0.0f ? CueProgress >= From : CueProgress > From) && CueProgress <= Progress;
				if (bCrossed) PlayCue(Step.Cue, ESoundRange::Foley);
			}
		}
	}
	LastReloadProgress = bReloading ? Progress : -1.0f;

	// 2) 정조준을 켜는 순간 (저격소총 스코프 소리)
	const bool bAiming = WeaponComp->IsAiming();
	if (bAiming && !bWasAiming) PlayCue(GetWeaponSounds(HeldItem).Zoom, ESoundRange::Foley);
	bWasAiming = bAiming;

	// 3) 체력 회복 키트: 사용을 시작하면 붕대 소리, 취소하거나 끝나면 끊는다
	UInteractionComponent* InteractComp = Survivor->GetInteraction();
	const bool bUsingMedkit = HeldItem == EItemId::Medkit && InteractComp && InteractComp->IsBusy();
	if (ItemAudio && bUsingMedkit != bWasUsingMedkit)
	{
		if (bUsingMedkit)
		{
			const FWeaponSoundCue& Cue = GetWeaponSounds(EItemId::Medkit).Use;
			if (USoundWave* Sound = Cue.IsSet() ? UAssetManager::Get().LoadSound(Cue.Paths[0]) : nullptr)
			{
				ItemAudio->SetSound(Sound);
				ItemAudio->SetVolumeMultiplier(Cue.Volume);
				ItemAudio->bAllowSpatialization = !IsLocallyViewed();
				ItemAudio->Play();
			}
		}
		else
		{
			ItemAudio->Stop();
		}
	}
	bWasUsingMedkit = bUsingMedkit;
}
