#include "EnginePCH.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Animation/AnimGraphInstance.h"
#include "Asset/AssetManager.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/ScriptComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Components/ZombieVoiceComponent.h"
#include "GameFramework/SwordCharacter.h"
#include "GameFramework/TestCharacter.h"
#include "Network/ReplicationManager.h"
#include "Render/SkeletalMesh.h"
#include "Render/Material.h"
#include "Render/Texture2D.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Game/CommonZombieAppearance.h"
#include "Game/EscapeGameMode.h"
#include "Game/GameTypes.h"
#include "Game/GameTuningLua.h"
#include "Game/Survivor/HealthComponent.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

namespace
{
	// 예전 데모 무기(ReactToHit)는 정수 체력 10에서 1씩 깎았다. 체력 100 기준으로 같은 타수가 되게 한다
	constexpr int32 LegacyHitDamage = 10;

	// 좀비 몸 크기 (m). 캡슐을 생존자(반지름 0.5)보다 가늘게 해서 좀비끼리 조밀하게 모이고,
	// 근접·밀치기 판정 안에 더 잘 들어오게 한다. 메시도 같은 비율로 줄인다
	constexpr float ZombieCapsuleRadius = 0.3f;
	constexpr float ZombieCapsuleHalfHeight = 0.85f;
	constexpr float ZombieMeshScale = 0.85f;
	constexpr float CorpseLifetimeSeconds = 5.0f;
	// FBX 기본 Specular(1.0)는 피부·옷이 번들거린다. 아주 약하고 넓게 퍼지는 반사만 남긴다
	constexpr float MatteSpecular = 0.02f;
	constexpr float MatteShininess = 4.0f;
	constexpr const char* CompassShirtTexture = "FBX/Infected_Common/Textures/cim_tshirt_cargos_compass.png";
	constexpr const char* CompassShirtAsset = "Runtime/CommonZombieCompassShirt";

	float ZombieRandomRange(float Min, float Max)
	{
		static std::mt19937 Random(std::random_device{}());
		return Min < Max ? std::uniform_real_distribution<float>(Min, Max)(Random) : Min;
	}

	// 좀비마다 애니메이션 시작 시점과 속도를 조금씩 달리해 군중이 같은 박자로 움직이지 않게 한다
	void RandomizeZombieAnimTiming(USkeletalMeshComponent* MeshComponent)
	{
		UAnimInstance* Anim = MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;
		if (!Anim) return;
		Anim->SetPlayRateScale(ZombieRandomRange(0.9f, 1.1f));
		Anim->SetStartTimeOffset(ZombieRandomRange(0.0f, 1.5f));
	}

	FVector RotateYaw(const FVector& V, float Degrees)
	{
		const float R = Degrees * 3.14159265f / 180.0f;
		const float C = std::cos(R);
		const float S = std::sin(R);
		return FVector(V.X * C - V.Y * S, V.X * S + V.Y * C, V.Z);
	}

	// 감지
	constexpr float PerceptionInterval = 0.2f;     // 초. 시야 판정 주기
	constexpr float EyeHeight = 0.6f;              // m. 캡슐 중심 기준 눈 높이
	constexpr float HordeDetectionRadius = 100.0f; // m. 웨이브(호드) 좀비가 생존자를 찾는 범위

	// 좀비 밟고 오르기 설정
	constexpr float ZombieClimbLayerStep = 1.15f;
	constexpr float ZombieClimbMaxHeight = 3.60f;
	constexpr float ZombieClimbUpSpeed = 4.2f;
	constexpr float ZombieClimbDownSpeed = 5.5f;
	constexpr float ZombieClimbHorizSpeedScale = 0.55f;
	constexpr float ZombieClimbTriggerDelay = 0.25f;
	constexpr float ZombieClimbBlockedSpeedRatio = 0.30f;
	constexpr float ZombieClimbBlockerSlowRatio = 0.45f;
	constexpr float ZombieClimbNeighborRadiusSq = 1.35f * 1.35f;
	constexpr float ZombieClimbBlockerAheadMin = 0.08f;
	constexpr float ZombieClimbBlockerAheadMax = 1.15f;
	constexpr float ZombieClimbBlockerSideSqMax = 0.65f * 0.65f;
	constexpr float ZombieClimbProgressMargin = 0.12f;
	constexpr float ZombieClimbSupportRadius = 0.55f;
	constexpr float ZombieClimbStepUpReach = 0.80f;
	constexpr float ZombieClimbGroundGrace = 0.65f;
	constexpr float ZombieClimbFallGravityScale = 1.4f;
	constexpr float ZombieClimbSameLayerHeight = 0.75f;
	constexpr float ZombieClimbSameLayerGap = 0.55f;

	const TArray<AZombieActor*>& GetActiveCombatZombies(UWorld* World)
	{
		static UWorld* CachedWorld = nullptr;
		static float CachedTime = -1.0f;
		static int32 CachedActorCount = -1;
		static TArray<AZombieActor*> CachedZombies;
		if (!World || !World->GetPersistentLevel())
		{
			CachedZombies.Reset();
			return CachedZombies;
		}
		const TArray<AActor*>& Actors = World->GetPersistentLevel()->GetActors();
		const float Now = World->GetTimeSeconds();
		if (CachedWorld == World && CachedTime == Now && CachedActorCount == Actors.Num())
		{
			return CachedZombies;
		}
		CachedWorld = World;
		CachedTime = Now;
		CachedActorCount = Actors.Num();
		CachedZombies.Reset();
		for (AActor* Actor : Actors)
		{
			AZombieActor* Zombie = Cast<AZombieActor>(Actor);
			if (!Zombie || Zombie->IsDead() || !Zombie->IsPooledActive() || World->IsPendingDestroy(Zombie))
			{
				continue;
			}
			CachedZombies.Add(Zombie);
		}
		return CachedZombies;
	}
}

bool AZombieActor::bDebugFreezeAI = false;
bool AZombieActor::bDebugSkipStalk = false;

CommonZombieAppearance::FCompassShirt CommonZombieAppearance::GetCompassShirt(const USkeletalMesh* Mesh)
{
	if (!Mesh) return {};
	const auto& Slots = Mesh->GetMaterialSlots();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		if (!Slots[Slot].DiffuseTexturePath.ends_with("cim_tshirt_cargos.png")) continue;
		const UMaterial* Source = Cast<UMaterial>(Mesh->GetMaterial(Slot));
		if (!Source) return {};
		UMaterial* Shirt = Cast<UMaterial>(UAssetManager::FindLoadedAsset(CompassShirtAsset));
		if (!Shirt)
		{
			UTexture2D* Texture = UAssetManager::GetAssetByPath<UTexture2D>(CompassShirtTexture);
			if (!Texture) return {};
			Shirt = UMaterial::CreateInstance(Source);
			Shirt->Textures[0] = Texture;
			UAssetManager::Get().RegisterAsset(CompassShirtAsset, Shirt);
		}
		// 게임에서 원본의 반사를 낮춘 뒤에도 로고 버전은 같은 옷감으로 보이게 한다.
		Shirt->SpecularColor = Source->SpecularColor;
		Shirt->SpecularFactor = Source->SpecularFactor;
		Shirt->Shininess = Source->Shininess;
		return { Slot, Shirt };
	}
	return {};
}

void CommonZombieAppearance::ApplyCompassShirt(USkeletalMeshComponent& Component, bool bShowLogo)
{
	const FCompassShirt Shirt = GetCompassShirt(Component.GetSkeletalMesh());
	if (!Shirt.Material) return;
	UMaterialInterface* Override = Component.GetOverrideMaterial(Shirt.Slot);
	if (bShowLogo && Override != Shirt.Material) Component.SetMaterial(Shirt.Slot, Shirt.Material);
	else if (!bShowLogo && Override == Shirt.Material) Component.SetMaterial(Shirt.Slot, nullptr);
}

AZombieActor::AZombieActor()
{
	SetReplicates(true);
	PrimaryActorTick.bCanEverTick = true;
	// CharacterMovement 속도는 cm 단위를 사용한다
	GetCharacterMovement()->MaxWalkSpeed = 400.0f;
	PathFollowingComponent = CreateDefaultSubobject<UPathFollowingComponent>("PathFollowingComponent");

	// 씬에 직접 놓은 좀비는 씬에 저장된 크기로 덮어써진다. 좀비는 ZombieSpawnVolume으로 배치한다
	GetCapsuleComponent()->CapsuleRadius = ZombieCapsuleRadius;
	GetCapsuleComponent()->CapsuleHalfHeight = ZombieCapsuleHalfHeight;
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	RightHandHitCapsule = CreateDefaultSubobject<UCapsuleComponent>("RightHandHitCapsule");
	RightHandHitCapsule->SetupAttachment(MeshComponent);
	RightHandHitCapsule->CapsuleRadius = 0.12f;
	RightHandHitCapsule->CapsuleHalfHeight = 0.20f;
	RightHandHitCapsule->bGenerateOverlapEvents = false;

	constexpr const char* EscapeMeshPath = CommonZombieAppearance::MeshPaths[0];
	USkeletalMesh* EscapeMesh = UAssetManager::GetAssetByPath<USkeletalMesh>(EscapeMeshPath);
	if (EscapeMesh)
	{
		// 메시를 설정하기 전에 GPU 스키닝을 켜야 처음부터 GPU용 메시 객체를 만든다.
		MeshComponent->SetPreferGPUSkinning(true);
	}

	ConfigureZombieAssets(
		EscapeMesh ? EscapeMeshPath : "Models/Zombie/SK_Zombie Idle_mixamorig_Hips.fbx.bin",
		"Animations/zombieanimgraph.animblueprint",
		FVector(ZombieMeshScale, ZombieMeshScale, ZombieMeshScale),
		FVector(0.0f, 0.0f, -ZombieCapsuleHalfHeight));
	CombatTuningScript = CreateDefaultSubobject<UScriptComponent>("CombatTuningScript");
	CombatTuningScript->SetScriptPath("Scripts/ZombieTuning.lua");
	StatusComponent = CreateDefaultSubobject<UZombieStatusComponent>("StatusComponent");
	StatusComponent->InitializeHealth(10);
	VoiceComponent = CreateDefaultSubobject<UZombieVoiceComponent>("VoiceComponent");
	BindStatusCallbacks();
}

void AZombieActor::BindStatusCallbacks()
{
	if (!StatusComponent)
	{
		StatusComponent = Cast<UZombieStatusComponent>(FindComponentByName("StatusComponent"));
	}
	if (!StatusComponent) return;
	StatusComponent->OnDamaged = [this](int32 DamageAmount, int32 NewHealth, AActor* Instigator)
	{
		HandleStatusDamaged(DamageAmount, NewHealth, Instigator);
	};
	StatusComponent->OnDied = [this](AActor* Killer)
	{
		HandleStatusDied(Killer);
	};
}

void AZombieActor::InitializeReplicatedPresentation()
{
	Super::InitializeReplicatedPresentation();
	BindStatusCallbacks();
	OnRep_CommonAppearance();
	OnRep_PooledActive();
}

void AZombieActor::SetCommonAppearance(int32 Index)
{
	if (GetClass() != AZombieActor::StaticClass() || Index == CommonAppearance) return;
	CommonAppearance = Index;
	OnRep_CommonAppearance();
}

void AZombieActor::ApplyMatteZombieMaterials(USkeletalMesh* Mesh)
{
	if (!Mesh) return;
	// 슬롯이 비면 GetMaterial이 공용 DefaultMaterial을 돌려주므로 그것은 건드리지 않는다
	const UMaterialInterface* DefaultMaterial = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");
	const uint32 SlotCount = static_cast<uint32>(Mesh->GetMaterialSlots().Num());
	for (uint32 Index = 0; Index < SlotCount; ++Index)
	{
		UMaterial* Material = Cast<UMaterial>(Mesh->GetMaterial(Index));
		if (!Material || Material == DefaultMaterial) continue;
		Material->SpecularColor = FVector(MatteSpecular, MatteSpecular, MatteSpecular);
		Material->SpecularFactor = 1.0f;
		Material->Shininess = MatteShininess;
	}
}

void AZombieActor::OnRep_CommonAppearance()
{
	if (GetClass() != AZombieActor::StaticClass() || CommonAppearance < 0 ||
		CommonAppearance >= CommonZombieAppearance::Count) return;

	USkeletalMeshComponent* Component = GetSkeletalMeshComponent();
	if (!Component) return;
	USkeletalMesh* Base = UAssetManager::GetAssetByPath<USkeletalMesh>(CommonZombieAppearance::MeshPaths[0]);
	const int32 MeshIndex = CommonZombieAppearance::GetMeshIndex(CommonAppearance);
	USkeletalMesh* Mesh = MeshIndex == 0 ? Base :
		UAssetManager::GetAssetByPath<USkeletalMesh>(CommonZombieAppearance::MeshPaths[MeshIndex]);
	if (!Mesh) Mesh = Base;
	if (!Mesh) return;
	const bool bShowLogo = CommonAppearance == CommonZombieAppearance::CompassAppearance;
	if (Component->GetSkeletalMesh() == Mesh)
	{
		CommonZombieAppearance::ApplyCompassShirt(*Component, bShowLogo);
		return;
	}
	ApplyMatteZombieMaterials(Mesh);

	// 같은 골격을 쓰는 의상 변형에 기존 일반 감염자의 래그돌을 연결한다.
	if (Base && !Mesh->GetPhysicsAsset()) Mesh->SetPhysicsAsset(Base->GetPhysicsAsset());
	Component->SetPreferGPUSkinning(true);
	Component->SetSkeletalMesh(Mesh);
	CommonZombieAppearance::ApplyCompassShirt(*Component, bShowLogo);
	RightHandBoneIndex = Component->FindBoneIndex("ValveBiped.Bip01_R_Hand");
	if (bPooledActive && !ZombieAnimBlueprintPath.empty() && Component->SetAnimBlueprint(ZombieAnimBlueprintPath))
		RandomizeZombieAnimTiming(Component);
}

int32 AZombieActor::GetHealth() const
{
	return StatusComponent ? StatusComponent->GetHealth() : 0;
}

bool AZombieActor::IsDead() const
{
	return bIsDead || !StatusComponent || StatusComponent->IsDead();
}

bool AZombieActor::CanLeaveCombatLOD() const
{
	if (IsDead() || IsStunned() || AbilityPhase != 0 || bClimbingZombies) return false;
	const USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent();
	const UAnimGraphInstance* Anim = Mesh ? Cast<UAnimGraphInstance>(Mesh->GetAnimInstance()) : nullptr;
	return !Anim || !Anim->IsStateActiveOrPending(FName("Attack"));
}

void AZombieActor::DeactivateToPool()
{
	if (!HasServerAuthority() || !bPoolManaged || !bPooledActive) return;
	StopWaveEntry();
	StopZombieClimb();
	ReleaseActiveAbilityEffects();
	SetAbilityState(0, nullptr);
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (GetSkeletalMeshComponent() && GetSkeletalMeshComponent()->IsRagdollActive()) StopRagdoll();
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
	if (StatusComponent) StatusComponent->ClearAllEffects();
	Target = nullptr;
	bPooledActive = false;
	CorpseLifeRemaining = -1.0f;
	OnRep_PooledActive();
}

void AZombieActor::ActivateFromPool(const FTransform& SpawnTransform)
{
	if (!HasServerAuthority() || !bPoolManaged || bPooledActive) return;
	if (GetRootComponent()) GetRootComponent()->SetTransform(SpawnTransform);
	if (StatusComponent)
	{
		StatusComponent->ClearAllEffects();
		StatusComponent->InitializeHealth(StatusComponent->GetMaxHealth());
	}
	bIsDead = false;
	bClientDeathPresentationApplied = false;
	CorpseLifeRemaining = -1.0f;
	Target = nullptr;
	AttackTimer = 0.0f;
	StunTimeLeft = 0.0f;
	PathRepathTimer = 0.0f;
	AggroExpireTime = -1.0f;
	NextPerceptionTime = 0.0f;
	bHordeMode = false;
	bAttackLanded = false;
	StopWaveEntry();
	StopZombieClimb();
	SetAbilityState(0, nullptr);
	EnterSpecialAIState(ESpecialAIState::Stalk);
	ResetPooledAbilityState();
	bPooledActive = true;
	OnRep_PooledActive();
}

void AZombieActor::OnRep_PooledActive()
{
	if (bPooledActive && VoiceComponent)
	{
		VoiceComponent->ResetVoice();
		LastVoiceAbilityPhase = AbilityPhase;
	}
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (MeshComponent)
	{
		MeshComponent->SetHiddenInGame(!bPooledActive);
		MeshComponent->SetComponentTickEnabled(bPooledActive);
		if (bPooledActive) MeshComponent->SetCollisionProfile(ECollisionProfile::CharacterMesh);
		else MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (bPooledActive && !ZombieAnimBlueprintPath.empty() && MeshComponent->SetAnimBlueprint(ZombieAnimBlueprintPath))
			RandomizeZombieAnimTiming(MeshComponent);
		if (!bPooledActive) MeshComponent->ClearReplicatedRagdollPose();
	}
	SetActorEnableCollision(bPooledActive);
	if (CapsuleComponent)
	{
		if (bPooledActive) CapsuleComponent->SetCollisionProfile(ECollisionProfile::Pawn);
		else CapsuleComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (RightHandHitCapsule) RightHandHitCapsule->bGenerateOverlapEvents = false;
	if (GetCharacterMovement()) GetCharacterMovement()->SetComponentTickEnabled(bPooledActive);
	if (PathFollowingComponent) PathFollowingComponent->SetComponentTickEnabled(bPooledActive);
	if (CombatTuningScript) CombatTuningScript->SetComponentTickEnabled(bPooledActive);
	PrimaryActorTick.SetTickFunctionEnable(bPooledActive);
	if (bPooledActive)
	{
		bClientDeathPresentationApplied = false;
		ResetDeathDissolve();
	}
}

void AZombieActor::DisableDefaultCombatTuningScript()
{
	if (CombatTuningScript)
	{
		CombatTuningScript->SetScriptPath("");
	}
}

void AZombieActor::ConfigureZombieAssets(
	const FString& MeshPath,
	const FString& AnimBlueprintPath,
	const FVector& MeshRelativeScale,
	const FVector& MeshRelativeLocation)
{
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (!MeshComponent)
	{
		return;
	}

	if (!MeshPath.empty())
	{
		USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(MeshPath);
		if (Mesh)
		{
			ApplyMatteZombieMaterials(Mesh);
			MeshComponent->SetRelativeLocation(MeshRelativeLocation);
			MeshComponent->SetRelativeScale3D(MeshRelativeScale);
			MeshComponent->SetSkeletalMesh(Mesh);
			ZombieAnimBlueprintPath = AnimBlueprintPath;
			if (!AnimBlueprintPath.empty() && !MeshComponent->SetAnimBlueprint(AnimBlueprintPath))
			{
				KRS_LOG(Error, "Failed to assign {} to AZombieActor ({})",
					AnimBlueprintPath, MeshComponent->GetAnimBlueprintError());
			}
			else if (!AnimBlueprintPath.empty())
			{
				RandomizeZombieAnimTiming(MeshComponent);
			}
		}
		else
		{
			if (MeshComponent->GetSkeletalMesh())
			{
				// 전용 FBX가 아직 임포트되지 않은 특수 좀비도 공통 좀비와 구별되게 표시한다.
				FVector4 Color(1.0f, 0.25f, 0.20f, 1.0f);
				float Scale = 1.0f;
				if (MeshPath.find("Smoker") != FString::npos) { Color = FVector4(0.85f, 0.45f, 0.20f, 1.0f); Scale = 0.95f; }
				else if (MeshPath.find("Hunter") != FString::npos) { Color = FVector4(0.30f, 0.90f, 0.35f, 1.0f); Scale = 0.80f; }
				else if (MeshPath.find("Spitter") != FString::npos) { Color = FVector4(0.75f, 0.30f, 0.90f, 1.0f); Scale = 0.90f; }
				else if (MeshPath.find("Charger") != FString::npos) { Color = FVector4(0.95f, 0.80f, 0.20f, 1.0f); Scale = 1.20f; }
				else if (MeshPath.find("Tank") != FString::npos) Scale = 1.40f;
				MeshComponent->SetRelativeScale3D(FVector(Scale, Scale, Scale));
				const int32 SlotCount = MeshComponent->GetSkeletalMesh()->GetMaterialSlots().Num();
				UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");
				for (int32 Index = 0; Index < SlotCount; ++Index)
				{
					if (!Base) continue;
					UMaterial* Tint = NewObject<UMaterial>();
					if (!Tint) continue;
					Tint->CopySettingsFrom(*Base);
					Tint->BaseColor = Color;
					Tint->EmissiveColor = FVector(Color.X, Color.Y, Color.Z);
					Tint->EmissiveFactor = 0.35f;
					MeshComponent->SetMaterial(Index, Tint);
				}
				KRS_LOG(Warning, "Using tinted common zombie mesh until {} is imported", MeshPath);
			}
			else
				KRS_LOG(Error, "Failed to load zombie mesh {} for AZombieActor", MeshPath);
		}
	}
}

void AZombieActor::BeginPlay()
{
	if (GetClass() == AZombieActor::StaticClass() && HasServerAuthority() && CommonAppearance < 0)
		SetCommonAppearance(CommonZombieAppearance::PickRandom());
	const bool bUseEscapeGameTuning = HasServerAuthority() && UsesEscapeGameTuning();
	if (bUseEscapeGameTuning) DisableDefaultCombatTuningScript();

	Super::BeginPlay();
	BindStatusCallbacks();
	if (bUseEscapeGameTuning)
	{
		GameTuningLua::Update();
		ApplyGameTuning();
	}
	else if (HasServerAuthority() && GetSpecialTuningName())
	{
		GameTuningLua::Update();
		ApplySpecialGameTuning();
	}

	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (MeshComponent && MeshComponent->GetSkeletalMesh())
	{
		RightHandBoneIndex = MeshComponent->FindBoneIndex("ValveBiped.Bip01_R_Hand");
		if (RightHandBoneIndex < 0) RightHandBoneIndex = MeshComponent->FindBoneIndex("mixamorig:RightHand");
	}
	if (RightHandHitCapsule)
		RightHandHitCapsule->OnComponentBeginOverlap.AddDynamic(this, &AZombieActor::OnRightHandOverlap);
	BindAbilityNotifies();
}

bool AZombieActor::UsesEscapeGameTuning() const
{
	UWorld* World = GetWorld();
	return GetClass() == AZombieActor::StaticClass() && World && Cast<AEscapeGameMode>(World->GetGameMode());
}

void AZombieActor::ApplyGameTuning()
{
	AppliedTuningVersion = GameTuningLua::GetVersion();
	if (!SetCombatTuning(GameTuning::ZombieDetectionRadius, GameTuning::ZombieAttackRadius,
		GameTuning::ZombieAttackCooldown, GameTuning::ZombieWalkSpeed * WorldToCm))
	{
		KRS_LOG(Warning, "[Zombie] GameTuning 좀비 전투 수치가 잘못돼 무시한다");
	}

	// 같은 최대 체력을 다시 읽어도 현재 체력을 채우지 않는다.
	const double TunedMaxHealth = GameTuning::ZombieMaxHealth;
	if (StatusComponent && !IsDead() && TunedMaxHealth >= 1.0 && TunedMaxHealth <= std::numeric_limits<int32>::max())
	{
		const int32 NewMaxHealth = static_cast<int32>(std::lround(TunedMaxHealth));
		if (StatusComponent->GetMaxHealth() != NewMaxHealth) StatusComponent->InitializeHealth(NewMaxHealth);
	}
}

void AZombieActor::ApplySpecialGameTuning()
{
	const char* Kind = GetSpecialTuningName();
	if (!Kind) return;
	AppliedTuningVersion = GameTuningLua::GetVersion();
	const auto Value = [Kind](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue(Kind, Field, Default);
	};
	SetCombatTuning(Value("DetectionRadius", DetectionRadius), Value("AttackRadius", AttackRadius),
		Value("AttackCooldown", AttackCooldown),
		Value("WalkSpeed", GetCharacterMovement()->MaxWalkSpeed / WorldToCm) * WorldToCm);
	BulletHitLaunchStrength = Value("BulletHitLaunchStrength", BulletHitLaunchStrength);
	RagdollBulletImpulseStrength = Value("RagdollBulletImpulseStrength", RagdollBulletImpulseStrength);
	StalkMinRange = Value("StalkMinRange", StalkMinRange);
	StalkMaxRange = Value("StalkMaxRange", StalkMaxRange);
	StalkTimeMin = Value("StalkTimeMin", StalkTimeMin);
	StalkTimeMax = Value("StalkTimeMax", StalkTimeMax);
	StalkGiveUpTime = Value("StalkGiveUpTime", StalkGiveUpTime);
	StalkOpportunityDot = Value("StalkOpportunityDot", StalkOpportunityDot);
	EngageTimeout = Value("EngageTimeout", EngageTimeout);
	RetreatTime = Value("RetreatTime", RetreatTime);
	RetreatMaxTime = Value("RetreatMaxTime", RetreatMaxTime);
	if (StatusComponent && !IsDead())
	{
		const int32 MaxHealth = static_cast<int32>(std::lround(Value("MaxHealth", static_cast<float>(StatusComponent->GetMaxHealth()))));
		if (MaxHealth > 0 && StatusComponent->GetMaxHealth() != MaxHealth) StatusComponent->InitializeHealth(MaxHealth);
	}
	ApplySpecialAbilityTuning();
}

void AZombieActor::EndPlay()
{
	StopZombieClimb();
	ReleaseActiveAbilityEffects();
	if (PathFollowingComponent)
	{
		PathFollowingComponent->CancelMove();
	}
	Super::EndPlay();
}

bool AZombieActor::HasServerAuthority() const
{
	UWorld* World = GetWorld();
	return !World || !World->IsNetClient();
}

bool AZombieActor::IsActorAliveInWorld(const AActor* Candidate) const
{
	if (!Candidate)
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel())
	{
		return false;
	}
	const TArray<AActor*>& Actors = World->GetPersistentLevel()->GetActors();
	for (int32 Index = 0; Index < Actors.Num(); ++Index)
	{
		if (Actors[Index] == Candidate)
		{
			return !World->IsPendingDestroy(Candidate) && IsValid(Candidate);
		}
	}
	return false;
}

uint32 AZombieActor::GetUniqueEffectSourceId() const
{
	if (GetNetActorId() != 0)
	{
		return GetNetActorId();
	}
	return GetUUID() != 0 ? GetUUID() : 1u;
}

void AZombieActor::FaceTargetHorizontal(const FVector& TargetLocation)
{
	FVector Direction = TargetLocation - GetActorLocation();
	Direction.Z = 0.0f;
	if (Direction.SizeSquared() <= 0.0001f || !GetRootComponent())
	{
		return;
	}
	const float Yaw = FMath::RadiansToDegrees(std::atan2(Direction.Y, Direction.X));
	GetRootComponent()->SetRelativeRotation(FRotator(0.0f, Yaw, 0.0f));
}

void AZombieActor::SetAbilityState(int32 NewPhase, AActor* PinnedTarget)
{
	// 능력이 끝나 Idle로 돌아오면(성공이든 빗나감이든) 잠깐 물러났다가 다시 간을 본다
	if (bUseStalkAI && AbilityPhase != 0 && NewPhase == 0 && HasServerAuthority())
	{
		EnterSpecialAIState(ESpecialAIState::Retreat);
	}
	if (AbilityPhase == 0 && NewPhase != 0 && HasServerAuthority() && VoiceComponent && !IsDead())
		VoiceComponent->Play(EZombieVoice::Attack);
	AbilityPhase = NewPhase;
	LastVoiceAbilityPhase = NewPhase;
	PinnedTargetActor = PinnedTarget;
	PinnedTargetNetActorId = (PinnedTarget && PinnedTarget->GetNetActorId() != 0)
		? static_cast<int32>(PinnedTarget->GetNetActorId())
		: 0;
}

bool AZombieActor::IsHeldByOtherSpecial(const AActor* Victim) const
{
	UWorld* World = GetWorld();
	if (!Victim || !World || !World->GetPersistentLevel()) return false;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		const AZombieActor* Zombie = Cast<AZombieActor>(Actor);
		if (Zombie && Zombie != this && Zombie->IsPinning(Victim)) return true;
	}
	return false;
}

bool AZombieActor::IsPinning(const AActor* Actor) const
{
	if (!Actor || IsDead() || !IsPooledActive())
	{
		return false;
	}
	if (PinnedTargetActor == Actor)
	{
		return true;
	}
	const uint32 ActorNetId = Actor->GetNetActorId();
	return ActorNetId != 0 && PinnedTargetNetActorId == static_cast<int32>(ActorNetId);
}

AActor* AZombieActor::ResolveReplicatedActorByNetId(int32 NetId) const
{
	if (NetId <= 0)
	{
		return nullptr;
	}
	UWorld* World = GetWorld();
	FReplicationManager* ReplicationManager = World ? World->GetReplicationManager() : nullptr;
	return ReplicationManager ? ReplicationManager->FindActorByNetId(static_cast<uint32>(NetId)) : nullptr;
}

float AZombieActor::PlayAbilityMontage(const FString& MontagePath, float PlayRate, const FString& StartSection)
{
	BindAbilityNotifies();
	return PlayAnimMontage(MontagePath, PlayRate, StartSection);
}

void AZombieActor::StopAbilityMontage(float BlendOutTime)
{
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent ? MeshComponent->GetAnimInstance() : nullptr))
	{
		Anim->StopMontage("", BlendOutTime);
	}
}

void AZombieActor::BindAbilityNotifies()
{
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent ? MeshComponent->GetAnimInstance() : nullptr))
	{
		Anim->BindMontageNotify([this](const FString& NotifyName)
		{
			OnAbilityNotify(NotifyName);
		});
	}
}

bool AZombieActor::IsValidTarget(ACharacter* Candidate) const
{
	if (!IsValid(Candidate) || Candidate == this || Cast<AZombieActor>(Candidate))
	{
		return false;
	}
	if (Candidate->IsSurvivorDead())
	{
		return false;
	}
	if (const ATestCharacter* PlayerCandidate = Cast<ATestCharacter>(Candidate))
	{
		if (PlayerCandidate->IsDead()) return false;
	}
	if (const ASwordCharacter* SwordCandidate = Cast<ASwordCharacter>(Candidate))
	{
		if (SwordCandidate->IsDead()) return false;
	}
	if (const UHealthComponent* Health = FindHealth(Candidate))
	{
		return !Health->IsDead();
	}
	return true;
}

ACharacter* AZombieActor::FindTarget()
{
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel())
	{
		return nullptr;
	}

	// Target은 원시 포인터라 대상 액터가 파괴되면 해제된 메모리를 가리킨다 (UE라면 TWeakObjectPtr가 막아 준다).
	// 역참조 없이 포인터 비교만으로 레벨에 아직 있는지 확인하고, 없으면 잊는다
	if (Target)
	{
		bool bStillInLevel = false;
		for (AActor* Actor : World->GetPersistentLevel()->GetActors())
		{
			if (Actor == Target)
			{
				bStillInLevel = !World->IsPendingDestroy(Actor);
				break;
			}
		}
		if (!bStillInLevel)
		{
			Target = nullptr;
			AggroExpireTime = 0.0f;
		}
	}

	const float Now = World->GetTimeSeconds();
	const bool bTargetRemembered = IsValidTarget(Target) && Now < AggroExpireTime;
	// 시야 레이캐스트는 PerceptionInterval마다 한다. 그 사이에는 쫓던 대상을 그대로 쫓는다
	if (Now < NextPerceptionTime && (bTargetRemembered || !Target))
	{
		return bTargetRemembered ? Target : nullptr;
	}
	NextPerceptionTime = Now + PerceptionInterval;

	const float ProximitySquared = DetectionRadius * DetectionRadius;
	const float SightRadius = FMath::Max(GameTuning::ZombieSightRadius, DetectionRadius);
	const float SightSquared = SightRadius * SightRadius;
	ACharacter* BestTarget = nullptr;
	float ClosestSquared = std::numeric_limits<float>::max();
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		if (!IsValidTarget(Candidate))
		{
			continue;
		}
		if (UHealthComponent* CandidateHealth = FindHealth(Candidate))
		{
			if (CandidateHealth->IsDead()) continue;   // 생존자: 빈사는 계속 노리고 사망은 무시한다
		}
		const float DistanceSquared = (Candidate->GetActorLocation() - GetActorLocation()).SizeSquared();
		if (DistanceSquared >= ClosestSquared) continue;
		// 가까우면 기척으로, 호드는 넓게, 그 밖은 눈에 보일 때만 알아챈다
		const bool bPerceived = DistanceSquared <= ProximitySquared ||
			(bHordeMode && DistanceSquared <= HordeDetectionRadius * HordeDetectionRadius) ||
			(DistanceSquared <= SightSquared && CanSee(Candidate, SightSquared));
		if (bPerceived)
		{
			ClosestSquared = DistanceSquared;
			BestTarget = Candidate;
		}
	}
	if (BestTarget)
	{
		AggroExpireTime = Now + GameTuning::ZombieAggroMemory;
		return BestTarget;
	}

	// 지금은 못 알아채도 방금까지 쫓던(소리를 들었거나 맞은) 대상은 기억이 남는 동안 쫓는다
	if (bTargetRemembered)
	{
		const float LoseRadius = FMath::Max(GameTuning::ZombieLoseRadius, SightRadius);
		if ((Target->GetActorLocation() - GetActorLocation()).SizeSquared() <= LoseRadius * LoseRadius)
		{
			return Target;
		}
	}
	return nullptr;
}

bool AZombieActor::CanSee(const ACharacter* Candidate, float SightRadiusSquared) const
{
	UWorld* World = GetWorld();
	if (!World || !Candidate) return false;

	const FVector Origin = GetActorLocation() + FVector(0.0f, 0.0f, EyeHeight);
	const FVector Goal = Candidate->GetActorLocation() + FVector(0.0f, 0.0f, 0.35f);
	const FVector Delta = Goal - Origin;
	const float DistanceSquared = Delta.SizeSquared();
	if (DistanceSquared > SightRadiusSquared) return false;
	const float Distance = std::sqrt(DistanceSquared);
	if (Distance <= SMALL_NUMBER) return true;

	// 시야각: 수평면에서 정면(Yaw)과의 각도
	const FVector Flat(Delta.X, Delta.Y, 0.0f);
	const float FlatLength = Flat.Size();
	if (FlatLength > SMALL_NUMBER)
	{
		const float YawRad = FMath::DegreesToRadians(GetActorRotation().Yaw);
		const float CosToTarget = (std::cos(YawRad) * Flat.X + std::sin(YawRad) * Flat.Y) / FlatLength;
		if (CosToTarget < std::cos(FMath::DegreesToRadians(GameTuning::ZombieSightHalfAngleDeg))) return false;
	}

	// 벽·지형에 가리면 못 본다. 다른 캐릭터(좀비 등)는 시야를 가리지 않는 것으로 친다
	FHitResult Hit;
	const FCollisionQueryParams Params(this);
	if (World->RaycastSingle(FRay(Origin, Delta / Distance), Hit, Distance, ECollisionChannel::Visibility, Params))
	{
		AActor* HitOwner = Hit.HitComponent ? Hit.HitComponent->GetOwner() : nullptr;
		if (HitOwner && HitOwner != Candidate && HitOwner != this && !Cast<ACharacter>(HitOwner))
		{
			return false;
		}
	}
	return true;
}

void AZombieActor::AlertTo(ACharacter* Source)
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || IsDead() || !bPooledActive || !IsValidTarget(Source)) return;
	const float Now = World->GetTimeSeconds();
	// 이미 다른 대상을 쫓고 있으면 그 대상을 유지한다 (소리 한 번에 우르르 표적을 바꾸지 않게)
	if (!IsValidTarget(Target) || Now >= AggroExpireTime || Target == Source)
	{
		if (!IsValidTarget(Target)) PlayVoiceEvent(EZombieVoice::Alert);
		Target = Source;
	}
	AggroExpireTime = Now + GameTuning::ZombieAggroMemory;
}

void AZombieActor::ReportNoise(UWorld* World, const FVector& Location, float Radius, ACharacter* Source)
{
	if (!World || !World->HasAuthority() || !World->GetPersistentLevel() || !IsValid(Source) || Radius <= 0.0f) return;
	const float RadiusSquared = Radius * Radius;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		AZombieActor* Zombie = Cast<AZombieActor>(Actor);
		if (!Zombie || Zombie->IsDead() || !Zombie->IsPooledActive()) continue;
		if ((Zombie->GetActorLocation() - Location).SizeSquared() <= RadiusSquared)
		{
			Zombie->AlertTo(Source);
		}
	}
}

bool AZombieActor::CanClimbOverZombies() const
{
	return !bUseStalkAI && GetSpecialTuningName() == nullptr;
}

void AZombieActor::StartZombieClimb()
{
	if (bClimbingZombies) return;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement) return;
	bClimbingZombies = true;
	SavedClimbGravityScale = Movement->GravityScale;
	SavedClimbAirControl = Movement->AirControl;
	if (CapsuleComponent)
	{
		CapsuleComponent->SetCollisionResponseToChannel(ECollisionChannel::Pawn, ECollisionResponse::Ignore);
	}
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	Movement->SetMovementMode(ECharacterMovementMode::Falling);
	Movement->GravityScale = 0.0f;
	Movement->AirControl = 0.0f;
}

void AZombieActor::StopZombieClimb()
{
	ClimbBlockedTime = 0.0f;
	bHasClimbCheckLocation = false;
	bClimbSupported = false;
	if (!bClimbingZombies) return;
	bClimbingZombies = false;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->GravityScale = SavedClimbGravityScale;
		Movement->AirControl = SavedClimbAirControl;
	}
	if (CapsuleComponent && bPooledActive && !IsDead())
	{
		CapsuleComponent->SetCollisionResponseToChannel(ECollisionChannel::Pawn, ECollisionResponse::Block);
	}
}

bool AZombieActor::UpdateZombieClimb(float DeltaTime, const FVector& TargetDirection,
	float HorizontalDistance, float StopDistance)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	UWorld* World = GetWorld();
	if (!CanClimbOverZombies() || !Target || !Movement || !World || Movement->IsLaunchActive())
	{
		StopZombieClimb();
		return false;
	}

	const TArray<AZombieActor*>& ActiveZombies = GetActiveCombatZombies(World);
	const FVector MyPos = GetActorLocation();
	const FVector TargetPos = Target->GetActorLocation();
	const float WalkSpeed = Movement->MaxWalkSpeed * CmToWorld;
	float ActualForwardSpeed = WalkSpeed;
	if (bHasClimbCheckLocation && DeltaTime > SMALL_NUMBER && TargetDirection.SizeSquared() > 0.001f)
	{
		const FVector Moved = MyPos - LastClimbCheckLocation;
		ActualForwardSpeed = (Moved.X * TargetDirection.X + Moved.Y * TargetDirection.Y) / DeltaTime;
	}
	LastClimbCheckLocation = MyPos;
	bHasClimbCheckLocation = true;

	bool bHasFrontBlocker = false;
	bool bHasStoppedFrontBlocker = false;
	bool bHasUnderfootSupport = false;
	float FrontBlockerBaseZ = -std::numeric_limits<float>::infinity();
	float UnderfootBaseZ = -std::numeric_limits<float>::infinity();
	float NearestBlockerHorizDist = std::numeric_limits<float>::infinity();
	FVector SameLayerPush = FVector::ZeroVector;

	for (AZombieActor* Other : ActiveZombies)
	{
		if (!Other || Other == this || Other->IsDead() || !Other->IsPooledActive()) continue;
		const FVector OtherPos = Other->GetActorLocation();
		const FVector Offset = OtherPos - MyPos;
		const float HorizSq = Offset.X * Offset.X + Offset.Y * Offset.Y;
		if (HorizSq > ZombieClimbNeighborRadiusSq) continue;
		const float HorizDist = std::sqrt(HorizSq);
		const float DeltaZ = Offset.Z;

		// 같은 층 좀비 간 겹침 완화
		if (std::fabs(DeltaZ) < ZombieClimbSameLayerHeight && HorizDist < ZombieClimbSameLayerGap)
		{
			FVector Away(-Offset.X, -Offset.Y, 0.0f);
			if (HorizDist < 0.001f)
			{
				Away = FVector(this < Other ? -1.0f : 1.0f, 0.0f, 0.0f);
				SameLayerPush += Away;
			}
			else
			{
				SameLayerPush += Away * ((ZombieClimbSameLayerGap - HorizDist) / HorizDist);
			}
		}

		// 바닥에 서 있거나 지지받는 좀비만 발판으로 인정
		const UCharacterMovementComponent* OtherMove = Other->GetCharacterMovement();
		const bool bOtherStable = Other->bClimbingZombies
			? Other->bClimbSupported
			: (!OtherMove || OtherMove->IsMovingOnGround());
		if (!bOtherStable) continue;

		// 목표에 더 가까운 전방 좀비만 막힘으로 판정
		if (TargetDirection.SizeSquared() > 0.001f)
		{
			const float Ahead = Offset.X * TargetDirection.X + Offset.Y * TargetDirection.Y;
			const float SideSq = std::max(0.0f, HorizSq - Ahead * Ahead);
			const FVector OtherToTarget(TargetPos.X - OtherPos.X, TargetPos.Y - OtherPos.Y, 0.0f);
			const float OtherDistToTarget = OtherToTarget.Size();
			if (Ahead > ZombieClimbBlockerAheadMin && Ahead < ZombieClimbBlockerAheadMax &&
				SideSq < ZombieClimbBlockerSideSqMax &&
				OtherDistToTarget < HorizontalDistance - ZombieClimbProgressMargin &&
				DeltaZ >= -0.55f && DeltaZ <= 1.35f)
			{
				bHasFrontBlocker = true;
				NearestBlockerHorizDist = std::min(NearestBlockerHorizDist, HorizDist);
				const FVector OtherVel = Other->GetVelocity();
				const float OtherForwardSpeed = OtherVel.X * TargetDirection.X + OtherVel.Y * TargetDirection.Y;
				if (OtherForwardSpeed < WalkSpeed * ZombieClimbBlockerSlowRatio || Other->bClimbingZombies)
				{
					bHasStoppedFrontBlocker = true;
				}
				FrontBlockerBaseZ = std::max(FrontBlockerBaseZ, OtherPos.Z);
			}
		}

		// 아래층 지지 좀비 판정
		if (HorizDist < ZombieClimbSupportRadius && DeltaZ <= -0.25f && DeltaZ >= -1.50f)
		{
			bHasUnderfootSupport = true;
			UnderfootBaseZ = std::max(UnderfootBaseZ, OtherPos.Z);
		}
	}

	if (!bClimbingZombies)
	{
		// 실제로 막혀 전진 속도가 크게 떨어졌을 때만 등반 시작
		if (bHasStoppedFrontBlocker && NearestBlockerHorizDist <= ZombieClimbStepUpReach &&
			HorizontalDistance > StopDistance &&
			ActualForwardSpeed < WalkSpeed * ZombieClimbBlockedSpeedRatio)
		{
			ClimbBlockedTime += DeltaTime;
			if (ClimbBlockedTime >= ZombieClimbTriggerDelay)
			{
				StartZombieClimb();
			}
		}
		else
		{
			ClimbBlockedTime = std::max(0.0f, ClimbBlockedTime - DeltaTime * 3.0f);
		}
		if (!bClimbingZombies) return false;
	}

	FCollisionQueryParams GroundParams(this);
	GroundParams.IgnoredActorClass = ACharacter::StaticClass();
	FHitResult GroundHit;
	const bool bFoundGround = World->RaycastSingle(
		FRay(MyPos, FVector(0.0f, 0.0f, -1.0f)),
		GroundHit,
		ZombieClimbMaxHeight + 3.0f,
		ECollisionChannel::Pawn,
		GroundParams);
	if (!bFoundGround)
	{
		bClimbSupported = false;
		Movement->GravityScale = SavedClimbGravityScale * ZombieClimbFallGravityScale;
		Movement->AirControl = SavedClimbAirControl;
		if (Movement->IsMovingOnGround())
		{
			StopZombieClimb();
			return false;
		}
		return true;
	}

	const float GroundCenterZ = GroundHit.ImpactPoint.Z + ZombieCapsuleHalfHeight;
	const float MaxStackZ = GroundCenterZ + ZombieClimbMaxHeight;
	const bool bNearGround = MyPos.Z <= GroundCenterZ + ZombieClimbGroundGrace;
	const bool bReachedTargetColumn = HorizontalDistance <= StopDistance && TargetPos.Z <= MyPos.Z + 0.6f;
	// 공중에서는 발밑 지지가 있어야 유지
	const bool bCanStepUp = bHasFrontBlocker && NearestBlockerHorizDist <= ZombieClimbStepUpReach &&
		(bNearGround || bHasUnderfootSupport);
	const bool bSupported = (bHasUnderfootSupport || bCanStepUp) && !bReachedTargetColumn;

	if (bSupported)
	{
		bClimbSupported = true;
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		Movement->SetMovementMode(ECharacterMovementMode::Falling);
		Movement->GravityScale = 0.0f;
		Movement->AirControl = 0.0f;
		const float SupportBaseZ = bCanStepUp ? std::max(UnderfootBaseZ, FrontBlockerBaseZ) : UnderfootBaseZ;
		const float DesiredZ = std::clamp(SupportBaseZ + ZombieClimbLayerStep, GroundCenterZ, MaxStackZ);
		const float ErrorZ = DesiredZ - MyPos.Z;
		const float VelZ = FMath::Clamp(ErrorZ * 6.0f, -ZombieClimbDownSpeed, ZombieClimbUpSpeed);
		if (HorizontalDistance <= StopDistance)
		{
			const FVector HoldPush = SameLayerPush.GetClampedToMaxSize(1.0f) * (WalkSpeed * 0.25f);
			Movement->Velocity = FVector(HoldPush.X, HoldPush.Y, VelZ);
		}
		else
		{
			FVector MoveDir = TargetDirection + SameLayerPush * 0.65f;
			MoveDir.Z = 0.0f;
			MoveDir = MoveDir.GetSafeNormal();
			const bool bRisingSteeply = ErrorZ > 0.65f && MyPos.Z < MaxStackZ - 0.2f;
			const float SpeedScale = bRisingSteeply ? 0.30f : ZombieClimbHorizSpeedScale;
			Movement->Velocity = FVector(MoveDir.X * WalkSpeed * SpeedScale,
				MoveDir.Y * WalkSpeed * SpeedScale, VelZ);
		}
		return true;
	}

	// 지지 상실 시 중력 낙하 후 착지하면 복귀
	const bool bJustLostSupport = bClimbSupported;
	bClimbSupported = false;
	Movement->GravityScale = SavedClimbGravityScale * ZombieClimbFallGravityScale;
	Movement->AirControl = SavedClimbAirControl;
	if (bJustLostSupport)
	{
		if (Movement->Velocity.Z > 0.0f) Movement->Velocity.Z = 0.0f;
		Movement->Velocity.X *= 0.35f;
		Movement->Velocity.Y *= 0.35f;
	}
	if (Movement->IsMovingOnGround() || MyPos.Z <= GroundCenterZ + 0.10f)
	{
		StopZombieClimb();
		return false;
	}
	if (bReachedTargetColumn)
	{
		Movement->Velocity.X *= 0.25f;
		Movement->Velocity.Y *= 0.25f;
	}
	return true;
}

void AZombieActor::UpdateMovement(float DeltaTime)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement)
	{
		return;
	}

	if (!Target || (StatusComponent && !StatusComponent->CanChase()))
	{
		StopZombieClimb();
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (Movement->IsMovingOnGround() && !Movement->IsLaunchActive()) Movement->StopMovementImmediately();
		return;
	}

	if (bUseStalkAI && !bDebugSkipStalk)
	{
		StopZombieClimb();
		UpdateSpecialAIMovement(DeltaTime);
		return;
	}

	FVector Direction = Target->GetActorLocation() - GetActorLocation();
	Direction.Z = 0.0f;
	const float HorizontalDistance = Direction.Size();
	const FVector TargetDirection = HorizontalDistance > 0.01f ? Direction / HorizontalDistance : FVector::ZeroVector;
	if (HorizontalDistance > 0.01f)
	{
		FaceTargetHorizontal(Target->GetActorLocation());
	}

	const float StopDistance = UsesEscapeGameTuning() ? GameTuning::ZombieChaseStopDistance : AttackRadius;
	if (UpdateZombieClimb(DeltaTime, TargetDirection, HorizontalDistance, StopDistance))
	{
		return;
	}

	if (HorizontalDistance <= 0.01f)
	{
		return;
	}

	if (HorizontalDistance <= StopDistance)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (Movement->IsMovingOnGround() && !Movement->IsLaunchActive()) Movement->StopMovementImmediately();
		return;
	}

	// 내비게이션 메시가 있으면 경로 추적을 사용하고 없으면 직선 이동으로 보완한다
	bool bFollowingNavPath = false;
	if (PathFollowingComponent)
	{
		PathRepathTimer -= DeltaTime;
		if (PathRepathTimer <= 0.0f || PathFollowingComponent->GetMoveState() != ENavMoveState::Following)
		{
			PathRepathTimer = 0.25f;
			const ENavPathStatus Status = PathFollowingComponent->RequestMoveTo(Target->GetActorLocation());
			bFollowingNavPath = (Status == ENavPathStatus::Success || Status == ENavPathStatus::PartialPath);
		}
		else
		{
			bFollowingNavPath = true;
		}
	}

	if (!bFollowingNavPath)
	{
		AddMovementInput(Direction, 1.0f);
	}
}

bool AZombieActor::CanCommitSpecialAbility() const
{
	if (!bUseStalkAI || bDebugSkipStalk) return true;
	// 준비 동작(포효·비명)이 있는 좀비는 그것까지 끝나야 능력을 쓴다
	return SpecialAIState == ESpecialAIState::Engage && (AbilityWindupTime <= 0.0f || bAbilityWindupDone);
}

void AZombieActor::EnterSpecialAIState(ESpecialAIState NewState)
{
	// 물러나지 않는 좀비(차저)는 물러날 자리에서 곧장 다시 다가간다
	if (NewState == ESpecialAIState::Retreat && !bRetreatAfterAbility) NewState = ESpecialAIState::Stalk;
	SpecialAIState = NewState;
	SpecialAIStateTime = 0.0f;
	AbilityWindupTimer = -1.0f;
	bAbilityWindupDone = false;
	if (NewState == ESpecialAIState::Stalk)
	{
		StalkDuration = ZombieRandomRange(StalkTimeMin, StalkTimeMax);
		// 도는 방향은 간보기를 시작할 때 한 번만 정한다. 도중에 뒤집으면 좌우로 왔다 갔다 하게 된다
		OrbitSign = ZombieRandomRange(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
		HopTimer = ZombieRandomRange(0.3f, 0.9f);
	}
	PathRepathTimer = 0.0f;
}

bool AZombieActor::IsTargetFacingMe(float MinDot) const
{
	if (!Target) return false;
	FVector ToMe = GetActorLocation() - Target->GetActorLocation();
	ToMe.Z = 0.0f;
	if (ToMe.SizeSquared() <= 0.0001f) return true;
	// 생존자는 시선(컨트롤 회전)대로 몸을 돌리므로 액터 앞 방향을 시선으로 쓴다
	FVector Forward = Target->GetActorQuat().GetForwardVector();
	Forward.Z = 0.0f;
	if (Forward.SizeSquared() <= 0.0001f) return true;
	return FVector::Dot(Forward.GetSafeNormal(), ToMe.GetSafeNormal()) >= MinDot;
}

void AZombieActor::MoveTowardLocation(const FVector& Goal, float DeltaTime)
{
	FVector Direction = Goal - GetActorLocation();
	Direction.Z = 0.0f;
	if (Direction.SizeSquared() <= 0.04f)
	{
		return;
	}

	bool bFollowingNavPath = false;
	if (PathFollowingComponent)
	{
		PathRepathTimer -= DeltaTime;
		if (PathRepathTimer <= 0.0f || PathFollowingComponent->GetMoveState() != ENavMoveState::Following)
		{
			PathRepathTimer = 0.25f;
			const ENavPathStatus Status = PathFollowingComponent->RequestMoveTo(Goal);
			bFollowingNavPath = (Status == ENavPathStatus::Success || Status == ENavPathStatus::PartialPath);
		}
		else
		{
			bFollowingNavPath = true;
		}
	}
	if (!bFollowingNavPath)
	{
		AddMovementInput(Direction, 1.0f);
	}
}

void AZombieActor::FaceMovementDirection(float DeltaTime)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	USceneComponent* Root = GetRootComponent();
	if (!Movement || !Root) return;
	FVector Velocity = GetVelocity();
	Velocity.Z = 0.0f;
	if (Velocity.SizeSquared() <= 0.01f) return;

	const float DesiredYaw = FMath::RadiansToDegrees(std::atan2(Velocity.Y, Velocity.X));
	const float CurrentYaw = GetActorRotation().Yaw;
	float Delta = std::fmod(DesiredYaw - CurrentYaw + 540.0f, 360.0f) - 180.0f;
	const float MaxStep = 540.0f * DeltaTime;
	Delta = FMath::Clamp(Delta, -MaxStep, MaxStep);
	Root->SetRelativeRotation(FRotator(0.0f, CurrentYaw + Delta, 0.0f));
}

void AZombieActor::StopSpecialAIMovement()
{
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (Movement && Movement->IsMovingOnGround() && !Movement->IsLaunchActive()) Movement->StopMovementImmediately();
}

void AZombieActor::UpdateSpecialAIMovement(float DeltaTime)
{
	SpecialAIStateTime += DeltaTime;

	const FVector TargetLocation = Target->GetActorLocation();
	FVector FromTarget = GetActorLocation() - TargetLocation;
	FromTarget.Z = 0.0f;
	const float Distance = FromTarget.Size();
	const FVector AwayDir = Distance > 0.01f ? FromTarget / Distance : -GetActorQuat().GetForwardVector();
	float AbilityMin = 0.0f;
	float AbilityMax = AttackRadius;
	GetSpecialAbilityRange(AbilityMin, AbilityMax);

	// 특수 감염자는 목표에게 걸어 들어가지 않는다. 멀리서 간을 보다가 능력 사거리 안에서 능력으로만 덤비고,
	// 목표가 다가오면 물러나 다시 거리를 벌린다. 간보는 동안 좌우로 왔다 갔다 하지 않는다:
	// 곧장 다가가 거리를 맞추고 멈춰 서거나(기본), 한 방향으로만 돈다(헌터)
	switch (SpecialAIState)
	{
	case ESpecialAIState::Stalk:
	{
		const bool bTargetPinned = IsHeldByOtherSpecial(Target);
		const bool bReady = IsSpecialAbilityReady() && (bPreferPinnedTargets || !bTargetPinned);
		const bool bOpportunity = bEngageOnSight || (bPreferPinnedTargets && bTargetPinned) ||
			!IsTargetFacingMe(StalkOpportunityDot) || SpecialAIStateTime >= StalkGiveUpTime;
		const bool bInAbilityRange = Distance >= AbilityMin && Distance <= AbilityMax;
		const float MinStalkTime = bEngageOnSight ? 0.0f : StalkDuration;

		if (bApproachToMelee)
		{
			// 차저: 능력이 준비돼 사거리 안이면 곧장 덤비고, 아니면 천천히 걸어 들어가 주먹으로 친다
			if (bReady && bInAbilityRange)
			{
				EnterSpecialAIState(ESpecialAIState::Engage);
				break;
			}
			FaceTargetHorizontal(TargetLocation);
			if (Distance > AttackRadius * 0.8f) MoveTowardLocation(TargetLocation, DeltaTime);
			else StopSpecialAIMovement();
			break;
		}

		// 목표가 간보기 거리 안쪽 깊숙이 들어왔다: 능력을 쓸 수 있으면 바로 쓰고, 아니면 물러난다
		if (Distance < StalkMinRange * 0.6f)
		{
			EnterSpecialAIState(bReady && bInAbilityRange ? ESpecialAIState::Engage : ESpecialAIState::Retreat);
			break;
		}
		if (bReady && SpecialAIStateTime >= MinStalkTime && bOpportunity)
		{
			EnterSpecialAIState(ESpecialAIState::Engage);
			break;
		}

		if (bStalkHop)
		{
			// 자키: 낄낄거리며 깡충깡충 뛴다
			HopTimer -= DeltaTime;
			if (HopTimer <= 0.0f && CanJump())
			{
				Jump();
				PlayVoiceEvent(EZombieVoice::Idle);
				HopTimer = ZombieRandomRange(0.6f, 1.3f);
			}
		}

		if (bStalkCircle)
		{
			// 헌터: 한 방향으로만 목표 둘레를 돈다. 너무 가까우면 바깥으로, 너무 멀면 안쪽으로 반지름을 맞춘다
			const float DesiredRadius = FMath::Clamp(Distance, StalkMinRange, StalkMaxRange);
			MoveTowardLocation(TargetLocation + RotateYaw(AwayDir, OrbitSign * 30.0f) * DesiredRadius, DeltaTime);
			FaceMovementDirection(DeltaTime);
		}
		else if (Distance > StalkMaxRange)
		{
			// 멀다: 목표 쪽으로 곧장 다가간다
			MoveTowardLocation(TargetLocation + AwayDir * (StalkMaxRange * 0.9f), DeltaTime);
			FaceMovementDirection(DeltaTime);
		}
		else if (Distance < StalkMinRange)
		{
			// 가깝다: 목표를 본 채 뒤로 물러나 거리를 맞춘다
			MoveTowardLocation(TargetLocation + AwayDir * (StalkMinRange * 1.1f), DeltaTime);
			FaceTargetHorizontal(TargetLocation);
		}
		else
		{
			// 알맞은 거리: 멈춰 서서 빈틈을 노린다
			StopSpecialAIMovement();
			FaceTargetHorizontal(TargetLocation);
		}
		break;
	}
	case ESpecialAIState::Engage:
		if (SpecialAIStateTime >= EngageTimeout || !IsSpecialAbilityReady() || Distance < AbilityMin)
		{
			// 사거리보다 가까워졌거나 시간 안에 못 썼다: 덤비지 말고 물러나 다시 간을 본다
			EnterSpecialAIState(ESpecialAIState::Retreat);
			break;
		}
		FaceTargetHorizontal(TargetLocation);
		if (Distance > AbilityMax * 0.9f)
		{
			// 사거리 끝까지만 다가간다
			MoveTowardLocation(TargetLocation + AwayDir * (AbilityMax * 0.8f), DeltaTime);
		}
		else if (AbilityWindupTime > 0.0f && !bAbilityWindupDone)
		{
			// 준비 동작: 멈춰 서서 포효(차저)·비명(헌터)을 지르고 잠깐 기다렸다가 능력을 쓴다
			StopSpecialAIMovement();
			if (AbilityWindupTimer < 0.0f)
			{
				AbilityWindupTimer = AbilityWindupTime;
				PlayVoiceEvent(EZombieVoice::Alert);
			}
			AbilityWindupTimer -= DeltaTime;
			if (AbilityWindupTimer <= 0.0f) bAbilityWindupDone = true;
		}
		else if (SpecialAIStateTime > 1.0f && Distance > AbilityMin + 2.0f)
		{
			// 사거리 안인데 능력이 안 나간다(시야가 막혔다 등): 조금만 좁혀 본다
			MoveTowardLocation(TargetLocation + AwayDir * (AbilityMin + 1.5f), DeltaTime);
		}
		else
		{
			StopSpecialAIMovement();
		}
		break;
	case ESpecialAIState::Retreat:
	{
		const bool bFarEnough = Distance >= StalkMinRange;
		// 스모커·스피터는 능력이 다시 준비될 때까지 계속 도망쳐 숨는다
		const bool bReadyToReturn = !bFleeUntilReady || IsSpecialAbilityReady();
		if ((SpecialAIStateTime >= RetreatTime && bFarEnough && bReadyToReturn) || SpecialAIStateTime >= RetreatMaxTime)
		{
			EnterSpecialAIState(ESpecialAIState::Stalk);
			break;
		}
		// 목표 반대쪽으로 곧장 물러난다
		MoveTowardLocation(TargetLocation + AwayDir * (Distance + 5.0f), DeltaTime);
		FaceMovementDirection(DeltaTime);
		break;
	}
	}
}

void AZombieActor::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (!Target || (StatusComponent && !StatusComponent->CanUseAbility()))
	{
		return;
	}

	FVector Direction = Target->GetActorLocation() - GetActorLocation();
	Direction.Z = 0.0f;
	if (Direction.SizeSquared() > AttackRadius * AttackRadius)
	{
		return;
	}

	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent ? MeshComponent->GetAnimInstance() : nullptr);
	if (Anim && AttackTimer <= 0.0f)
	{
		Anim->RequestAttack();
		AttackTimer = AttackCooldown;
		bAttackLanded = false;
		PlayVoiceEvent(EZombieVoice::Attack);
	}
}

void AZombieActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || !HasServerAuthority()) return;
	if (AppliedTuningVersion != GameTuningLua::GetVersion())
	{
		if (UsesEscapeGameTuning()) ApplyGameTuning();
		else if (GetSpecialTuningName()) ApplySpecialGameTuning();
	}

	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent->GetAnimInstance());
	if (!bPooledActive) return;
	if (!IsDead() && VoiceComponent) VoiceComponent->TickAmbient(DeltaTime, GetActorLocation());
	if (IsDead())
	{
		if (CorpseLifeRemaining >= 0.0f)
		{
			CorpseLifeRemaining = FMath::Max(0.0f, CorpseLifeRemaining - DeltaTime);
			if (CorpseLifeRemaining <= 0.0f)
			{
				if (MeshComponent && MeshComponent->IsRagdollActive()) StopRagdoll();
				if (bPoolManaged) DeactivateToPool();
				else Destroy();
				return;
			}
		}
		if (RightHandHitCapsule) RightHandHitCapsule->bGenerateOverlapEvents = false;
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		if (UsesDeathBurst())
			UpdateDeathDissolve(DeltaTime);
		else if (MeshComponent && MeshComponent->HasArticulatedBodies() && !MeshComponent->IsRagdollActive())
			StartRagdoll();
		return;
	}
	static const FName AttackStateName("Attack");
	static const FName HitStateName("Hit");
	if (bUseBaseRightHandMelee && RightHandHitCapsule)
	{
		RightHandHitCapsule->bGenerateOverlapEvents = Anim && Anim->IsStateActiveOrPending(AttackStateName) &&
			RightHandBoneIndex >= 0;
		if (RightHandBoneIndex >= 0)
		{
			const FMatrix HandOffset = FTransform(FRotator(0.0f, 0.0f, 0.0f), FVector(0.0f, 0.0f, 0.10f)).GetLocalMatrix();
			RightHandHitCapsule->SetWorldTransform(HandOffset * MeshComponent->GetBoneWorldMatrix(RightHandBoneIndex), false);
		}
	}
	else if (RightHandHitCapsule)
	{
		RightHandHitCapsule->bGenerateOverlapEvents = false;
	}

	AttackTimer = FMath::Max(0.0f, AttackTimer - DeltaTime);
	if (UpdateWaveRoofDrop(DeltaTime)) return;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (IsStunned() || bDebugFreezeAI)
	{
		StopZombieClimb();
		StunTimeLeft = FMath::Max(0.0f, StunTimeLeft - DeltaTime);
		if (RightHandHitCapsule) RightHandHitCapsule->bGenerateOverlapEvents = false;
		if (bDebugFreezeAI)
		{
			Target = nullptr;
			if (PathFollowingComponent && (!Movement || !Movement->IsLaunchActive())) PathFollowingComponent->CancelMove();
		}
		if (Movement && Movement->IsMovingOnGround() && !Movement->IsLaunchActive()) Movement->StopMovementImmediately();
		return;
	}
	if (UpdateWaveWaypoints(DeltaTime)) return;

	ACharacter* const PreviousTarget = Target;
	Target = FindTarget();
	if (Target && !PreviousTarget) PlayVoiceEvent(EZombieVoice::Alert);
	const bool bStopForAnimation = Anim && (Anim->IsStateActiveOrPending(HitStateName) ||
		(!UsesEscapeGameTuning() && Anim->IsStateActiveOrPending(AttackStateName)));
	if (!Target || bStopForAnimation)
	{
		StopZombieClimb();
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		if (Movement && Movement->IsMovingOnGround() && !Movement->IsLaunchActive()) Movement->StopMovementImmediately();
		return;
	}

	UpdateMovement(DeltaTime);
	TryPrimaryAttack(DeltaTime);
}

void AZombieActor::OnRightHandOverlap(UPrimitiveComponent* Self, AActor* OtherActor, UPrimitiveComponent* OtherComponent)
{
	(void)OtherComponent;
	if (!HasServerAuthority() || !bUseBaseRightHandMelee) return;
	if (Self != RightHandHitCapsule || !RightHandHitCapsule->bGenerateOverlapEvents) return;
	if (!IsValid(OtherActor) || OtherActor == this || Cast<AZombieActor>(OtherActor)) return;
	// 생존자 (UHealthComponent): 공격 한 번에 한 번만 피해를 준다
	if (UHealthComponent* TargetHealth = FindHealth(OtherActor))
	{
		if (bAttackLanded || TargetHealth->IsDead()) return;
		bAttackLanded = true;
		FDamageInfo Info;
		Info.Amount = GameTuning::ZombieAttackDamage;
		Info.Source = EDamageSource::Zombie;
		Info.Instigator = this;
		Info.bZombieMelee = true;
		TargetHealth->ApplyDamage(Info);
		return;
	}
	if (ACharacter* Character = Cast<ACharacter>(OtherActor))
	{
		Character->TakeZombieMeleeDamage(1, this);
	}
}

void AZombieActor::ReactToHit()
{
	ApplyDamage(UsesEscapeGameTuning() ? LegacyHitDamage : 1, nullptr);
}

void AZombieActor::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	if (!HasServerAuthority() || DamageAmount <= 0 || IsDead() || !StatusComponent) return;
	StatusComponent->ApplyDamage(DamageAmount, DamageInstigator);
}

void AZombieActor::HandleStatusDamaged(int32 DamageAmount, int32 NewHealth, AActor* Instigator)
{
	(void)DamageAmount;
	if (NewHealth <= 0) return;
	PlayVoiceEvent(EZombieVoice::Pain);
	// 맞으면 쏜 사람을 알아챈다
	if (ACharacter* Attacker = Cast<ACharacter>(Instigator)) AlertTo(Attacker);
	if (UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(GetSkeletalMeshComponent() ? GetSkeletalMeshComponent()->GetAnimInstance() : nullptr))
	{
		Anim->RequestHit();
	}
}

void AZombieActor::HandleStatusDied(AActor* Killer)
{
	bIsDead = true;
	if (HasServerAuthority())
	{
		OnDeath(Killer);
	}
	else
	{
		ApplyClientDeathPresentation();
	}
}

void AZombieActor::ApplyClientDeathPresentation()
{
	if (bClientDeathPresentationApplied)
	{
		return;
	}
	bClientDeathPresentationApplied = true;
	// 클라이언트는 래그돌을 직접 돌리지 않는다. 서버 래그돌 자세는 RagdollPose 패킷으로 덮어 그린다
	PlayDeathPresentation(false);
}

void AZombieActor::PlayDeathPresentation(bool bAllowRagdoll)
{
	// 서버는 늘 내고, 클라이언트는 막 복제된(이미 죽어 있던) 좀비면 내지 않는다
	if (VoiceComponent && (bAllowRagdoll || !VoiceComponent->IsFreshlySpawned())) VoiceComponent->Play(EZombieVoice::Death);
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	UAnimGraphInstance* Anim = Cast<UAnimGraphInstance>(MeshComponent ? MeshComponent->GetAnimInstance() : nullptr);
	if (UsesDeathBurst())
	{
		// 터지는 감염자: 몸은 녹아 사라지고 연기·재 파티클만 남는다. 서버·클라이언트가 각자 같은 연출을 한다
		if (CapsuleComponent)
		{
			CapsuleComponent->bGenerateOverlapEvents = false;
			CapsuleComponent->BodyInstance.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (Anim) Anim->StopMontage("", 0.05f);
		StartDeathDissolve();
		return;
	}

	const bool bStartedRagdoll = bAllowRagdoll && MeshComponent && MeshComponent->HasArticulatedBodies() && StartRagdoll();
	if (bStartedRagdoll) return;
	if (CapsuleComponent)
	{
		CapsuleComponent->bGenerateOverlapEvents = false;
		CapsuleComponent->BodyInstance.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (Anim)
	{
		Anim->StopMontage("", 0.08f);
		Anim->RequestDeath();
	}
}

void AZombieActor::TickReplicatedPresentation(float DeltaTime)
{
	Super::TickReplicatedPresentation(DeltaTime);
	UpdateDeathDissolve(DeltaTime);
	if (VoiceComponent && bPooledActive && !bIsDead) VoiceComponent->TickAmbient(DeltaTime, GetActorLocation());
}

void AZombieActor::PlayVoiceEvent(EZombieVoice Kind)
{
	if (!VoiceComponent || !HasServerAuthority() || IsDead() || !bPooledActive) return;
	if (!VoiceComponent->Play(Kind)) return;
	VoiceCueSerial = (VoiceCueSerial + 1) & 0xFF;
	VoiceCue = (static_cast<int32>(Kind) + 1) * 256 + VoiceCueSerial;
}

void AZombieActor::OnRep_VoiceCue()
{
	const int32 Kind = VoiceCue / 256 - 1;
	if (!VoiceComponent || Kind < 0 || Kind >= static_cast<int32>(EZombieVoice::Count)) return;
	if (VoiceComponent->IsFreshlySpawned() || bIsDead || !bPooledActive) return;
	VoiceComponent->Play(static_cast<EZombieVoice>(Kind));
}

void AZombieActor::StartWaveEntry(bool bDropFromRoof, const FVector& InDropStart,
	const FVector& InDropLanding, const TArray<FVector>& InWaypoints)
{
	if (!HasServerAuthority()) return;
	StopWaveEntry();
	SetHordeMode(true);
	WaveWaypoints = InWaypoints;
	NextWaveWaypointIndex = 0;
	if (!bDropFromRoof || InDropStart.Z - InDropLanding.Z < 0.5f) return;

	const float ExtraHeight = CapsuleComponent ? FMath::Max(0.0f, CapsuleComponent->CapsuleHalfHeight - 0.85f) : 0.0f;
	RoofDropStart = InDropStart + FVector(0.0f, 0.0f, ExtraHeight);
	RoofDropLanding = InDropLanding + FVector(0.0f, 0.0f, ExtraHeight);
	RoofDropElapsed = 0.0f;
	RoofDropDuration = std::sqrt(2.0f * (RoofDropStart.Z - RoofDropLanding.Z) / 9.81f);
	bRoofDropping = true;

	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->StopMovementImmediately();
		Movement->SetComponentTickEnabled(false);
	}
	if (USceneComponent* Root = GetRootComponent())
		Root->SetWorldLocation(RoofDropStart, false, ETeleportType::TeleportPhysics);
	FaceTargetHorizontal(RoofDropLanding);
}

void AZombieActor::StopWaveEntry()
{
	if (bRoofDropping)
	{
		bRoofDropping = false;
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			if (bPooledActive) Movement->SetComponentTickEnabled(true);
			Movement->StopMovementImmediately();
		}
	}
	RoofDropElapsed = 0.0f;
	RoofDropDuration = 0.0f;
	WaveWaypoints.Empty();
	NextWaveWaypointIndex = 0;
}

bool AZombieActor::UpdateWaveRoofDrop(float DeltaTime)
{
	if (!bRoofDropping) return false;
	RoofDropElapsed = std::min(RoofDropDuration, RoofDropElapsed + DeltaTime);
	const float Alpha = RoofDropDuration > 0.001f ? RoofDropElapsed / RoofDropDuration : 1.0f;
	FVector Position = RoofDropStart + (RoofDropLanding - RoofDropStart) * Alpha;
	Position.Z = RoofDropStart.Z + (RoofDropLanding.Z - RoofDropStart.Z) * Alpha * Alpha;
	if (USceneComponent* Root = GetRootComponent())
		Root->SetWorldLocation(Position, false, ETeleportType::TeleportPhysics);
	FaceTargetHorizontal(RoofDropLanding);
	if (RoofDropElapsed >= RoofDropDuration)
	{
		bRoofDropping = false;
		if (USceneComponent* Root = GetRootComponent())
			Root->SetWorldLocation(RoofDropLanding, false, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			Movement->SetComponentTickEnabled(true);
			Movement->StopMovementImmediately();
		}
	}
	return true;
}

bool AZombieActor::UpdateWaveWaypoints(float DeltaTime)
{
	if (NextWaveWaypointIndex >= WaveWaypoints.Num()) return false;
	// 경로 이동 중 가까운 생존자를 시야에 포착하면 즉시 전투로 전환한다
	if (ACharacter* Spotted = FindTarget(); Spotted && CanSee(Spotted, 144.0f))
	{
		WaveWaypoints.Empty();
		NextWaveWaypointIndex = 0;
		return false;
	}
	while (NextWaveWaypointIndex < WaveWaypoints.Num())
	{
		FVector Delta = WaveWaypoints[NextWaveWaypointIndex] - GetActorLocation();
		Delta.Z = 0.0f;
		if (Delta.SizeSquared() <= 4.0f)
		{
			++NextWaveWaypointIndex;
			continue;
		}
		break;
	}
	if (NextWaveWaypointIndex >= WaveWaypoints.Num())
	{
		WaveWaypoints.Empty();
		NextWaveWaypointIndex = 0;
		return false;
	}
	MoveTowardLocation(WaveWaypoints[NextWaveWaypointIndex], DeltaTime);
	FaceMovementDirection(DeltaTime);
	return true;
}

void AZombieActor::OnDeath(AActor* Killer)
{
	(void)Killer;
	StopWaveEntry();
	StopZombieClimb();
	CorpseLifeRemaining = CorpseLifetimeSeconds;
	ReleaseActiveAbilityEffects();
	SetAbilityState(0, nullptr);
	if (RightHandHitCapsule) RightHandHitCapsule->bGenerateOverlapEvents = false;
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();
	if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();

	PlayDeathPresentation(true);
	// 래그돌을 실행할 수 없는 메시도 사망 포즈를 5초 유지한 뒤 제거한다.
}

void AZombieActor::OnRep_IsDead()
{
	if (!bIsDead)
	{
		return;
	}
	ApplyClientDeathPresentation();
}

void AZombieActor::OnRep_AbilityState()
{
	// 능력을 막 시작했으면(0 → 0 아님) 공격 소리를 낸다. 서버는 SetAbilityState에서 낸다
	if (LastVoiceAbilityPhase == 0 && AbilityPhase != 0 && VoiceComponent && !VoiceComponent->IsFreshlySpawned() && !bIsDead)
		VoiceComponent->Play(EZombieVoice::Attack);
	LastVoiceAbilityPhase = AbilityPhase;
	OnAbilityStateReplicated();
}

void AZombieActor::Stun(float Seconds, const FVector& Push, bool bLaunchUpward)
{
	if (!HasServerAuthority() || IsDead() || !std::isfinite(Seconds) || Seconds <= 0.0f) return;
	StopZombieClimb();
	StunTimeLeft = FMath::Max(StunTimeLeft, Seconds);
	if (RightHandHitCapsule) RightHandHitCapsule->bGenerateOverlapEvents = false;
	// 경로 이동을 먼저 취소해 새로 적용할 밀치기 속도가 사라지지 않게 한다.
	if (PathFollowingComponent) PathFollowingComponent->CancelMove();

	FVector Horizontal = Push;
	Horizontal.Z = 0.0f;
	const float Distance = Horizontal.Size();
	if (!std::isfinite(Distance) || Distance <= 0.001f) return;
	constexpr float Gravity = 9.81f;
	FVector LaunchVelocity;
	if (bLaunchUpward)
	{
		// 45도 포물선: 수평·수직 속도가 같고, 비행 거리 = 2v²/g 이므로 v = sqrt(g·Distance/2)
		// (6m면 v ≈ 5.4m/s, 최고 높이 ≈ 1.5m, 체공 ≈ 1.1초)
		const float Speed = std::sqrt(Gravity * Distance * 0.5f);
		LaunchVelocity = Horizontal * (Speed / Distance);
		LaunchVelocity.Z = Speed;
		// 공중에서 깨어나지 않게 착지 직후까지 기절을 늘린다
		StunTimeLeft = FMath::Max(StunTimeLeft, 2.0f * Speed / Gravity + 0.3f);
	}
	else
	{
		// 짧게 띄워서 AirTime 동안 Distance만큼 날아가게 한다 (착지 후 약간 미끄러짐)
		constexpr float AirTime = 0.3f;
		LaunchVelocity = Horizontal * (1.0f / AirTime);
		LaunchVelocity.Z = Gravity * AirTime * 0.5f;
	}
	if (UCharacterMovementComponent* Movement = GetCharacterMovement()) Movement->Launch(LaunchVelocity);
}

bool AZombieActor::SetHealth(int32 InHealth)
{
	return StatusComponent && StatusComponent->SetHealth(InHealth);
}

bool AZombieActor::SetCombatTuning(float InDetectionRadius, float InAttackRadius,
	float InAttackCooldown, float InWalkSpeed)
{
	if (!std::isfinite(InDetectionRadius) || InDetectionRadius <= 0.0f ||
		!std::isfinite(InAttackRadius) || InAttackRadius <= 0.0f ||
		!std::isfinite(InAttackCooldown) || InAttackCooldown < 0.0f ||
		!std::isfinite(InWalkSpeed) || InWalkSpeed < 0.0f) return false;
	DetectionRadius = InDetectionRadius;
	AttackRadius = InAttackRadius;
	AttackCooldown = InAttackCooldown;
	GetCharacterMovement()->MaxWalkSpeed = InWalkSpeed;
	return true;
}
