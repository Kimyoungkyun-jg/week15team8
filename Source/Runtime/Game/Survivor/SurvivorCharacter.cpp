#include "EnginePCH.h"
#include "Game/EscapeHUD.h"
#include "Game/EscapeNetwork.h"
#include "Game/World/PickupActor.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/InteractionComponent.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/World/InteractableActor.h"
#include "Game/ItemTable.h"
#include "Game/GameTuningLua.h"
#include "Animation/AnimGraphInstance.h"
#include "Asset/AssetManager.h"
#include "Camera/CameraComponent.h"
#include "Game/Lobby/CoopGameInstance.h"
#include "Engine/GameplayStatics.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Collision/CollisionQueryParams.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Components/CapsuleComponent.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Engine/GameplayStatics.h"
#include "Game/EscapeGameMode.h"
#include "Game/World/HeliFinaleRadio.h"
#include "Input/KeyCode.h"
#include "Network/ReplicationManager.h"
#include "Render/Mesh.h"
#include "Render/SkeletalMesh.h"
#include "Render/Material.h"
#include <algorithm>
#include <cmath>

namespace
{
	// 캡슐 중심 기준 카메라(눈) 높이. 캡슐 HalfHeight = 1m, 메시 발끝 = -1m
	constexpr float StandEyeHeight = 0.65f;    // TODO 조정: 캐릭터 메시 눈 높이에 맞춘다
	constexpr float CrouchEyeHeight = 0.15f;   // TODO 조정: 앉았을 때 카메라 높이 (캡슐은 그대로)
	constexpr float DownedEyeHeight = -0.6f;   // TODO 조정: 누운 자세 카메라 높이
	constexpr float CrouchTransitionDuration = 0.20f;
	const FVector DebugThirdPersonOffset(-4.0f, 0.0f, 0.0f);   // F5 3인칭: 눈 높이에서 뒤로 4m
	constexpr float DebugOrbitDistance = 3.0f;                 // F5 3인칭 Orbit: 캐릭터 중심으로부터 거리(m)
	constexpr float DebugOrbitFocusZOffset = -0.35f;           // 눈 높이보다 살짝 아래(가슴 높이)를 중심으로 회전
	constexpr float OrbitSensitivity = 0.2f;
	constexpr float DeathOrbitDistance = 3.0f;
	constexpr float DeathOrbitProbeRadius = 0.12f;
	const FRotator DeathOrbitStartRotation(25.0f, 180.0f, 0.0f);
	constexpr float Gravity = 9.81f;
	constexpr const char* SurvivorMeshPaths[] = {
		"FBX/Survivor_Nick/Survivor_Nick.fbx.bin",
		"FBX/Coach_Pistol/Coach_Pistol.fbx.bin",
		"FBX/Rochelle_Pistol/Rochelle_Pistol.fbx.bin",
		"FBX/Ellis_Pistol/Ellis_Pistol.fbx.bin",
	};
	constexpr int32 SurvivorCharacterCount = static_cast<int32>(std::size(SurvivorMeshPaths));
	constexpr float SurvivorMeshScale = 1.0f;
	constexpr float SurvivorMeshYaw = 0.0f;
	constexpr float SurvivorSpecularFactor = 0.15f;   // FBX 기본 Specular(1.0)의 과도한 광택 완화
	constexpr float SurvivorShininess = 12.0f;
	const char* const HandSocketName = "ValveBiped.weapon_bone";   // L4D2 오른손 무기 부착 본

	constexpr int32 KeyLButton = static_cast<int32>(EKeyCode::LButton);
	constexpr int32 KeyRButton = static_cast<int32>(EKeyCode::RButton);
	constexpr int32 KeyE = static_cast<int32>(EKeyCode::E);

	// 무기 종류별 애니메이션 자세 인덱스 (0=긴 총기, 1=권총, 2=SMG, 3=근접무기, 4=회복 아이템)
	float GetWeaponPoseValue(ELifeState Life, EItemId Id)
	{
		if (Life != ELifeState::Alive) return 0.0f;
		if (Id == EItemId::Pistol) return 1.0f;
		if (Id == EItemId::SMG) return 2.0f;
		const FItemDef& Def = GetItemDef(Id);
		if (Def.IsMelee()) return 3.0f;
		if (Def.IsHealItem()) return 4.0f;
		return 0.0f;
	}

	// 손에 든 물건 메시 교체. MeshPath가 비었으면 임시 모양(늘린 Cube), 그것도 없으면 숨긴다
	void ApplyWeaponMesh(UStaticMeshComponent* WeaponMesh, const FItemDef& Def)
	{
		if (!WeaponMesh) return;
		if (Def.MeshPath && Def.MeshPath[0] != '\0')
		{
			if (UStaticMesh* Mesh = UAssetManager::GetAssetByPath<UStaticMesh>(Def.MeshPath))
			{
				WeaponMesh->SetStaticMesh(Mesh);
				WeaponMesh->SetRelativeScale3D(FVector(1.0f, 1.0f, 1.0f));
				WeaponMesh->SetVisibility(true);
				return;
			}
		}
		const FWeaponPlaceholderShape& Shape = GetWeaponPlaceholderShape(Def.Id);
		if (Shape.Size.X <= 0.0f)
		{
			WeaponMesh->SetVisibility(false);
			return;
		}
		WeaponMesh->SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Cube"));
		if (Shape.MaterialPath[0] != '\0')
		{
			if (UMaterialInterface* Material = UAssetManager::LoadMaterialAsset(Shape.MaterialPath))
				WeaponMesh->SetMaterial(0, Material);
		}
		WeaponMesh->SetRelativeScale3D(Shape.Size);
		WeaponMesh->SetVisibility(true);
	}
}

ASurvivorCharacter::ASurvivorCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	// 1인칭: 몸통은 Yaw만 컨트롤러를 따르고(ACharacter 기본값), 카메라는 ControlRotation(Pitch 포함)을 그대로 쓴다
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	// 임시 모델: UAL2 마네킹 (실제 애셋은 나중에 교체). 캡슐(높이 2m) 바닥에 발이 오게 내린다
	if (USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent())
	{
		MeshComponent->SetRelativeLocation(FVector(0.0f, 0.0f, -1.0f));
		MeshComponent->SetRelativeScale3D(FVector(SurvivorMeshScale, SurvivorMeshScale, SurvivorMeshScale));   // UAL2는 cm 단위로 들어와 100배 크다
		MeshComponent->SetRelativeRotation(FRotator(0.0f, SurvivorMeshYaw, 0.0f));   // 모델 정면을 캐릭터 정면(+X)에 맞춘다
		if (USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(SurvivorMeshPaths[0]))
			MeshComponent->SetSkeletalMesh(Mesh);
		else
			KRS_LOG(Error, "Failed to load {} for ASurvivorCharacter", SurvivorMeshPaths[0]);
	}

	Camera = CreateDefaultSubobject<UCameraComponent>("Camera");
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.0f, 0.0f, StandEyeHeight));
	Camera->bUsePawnControlRotation = true;
	Camera->SetExternalInputManaged(true);   // 에디터식 카메라 자체 입력 끄기

	Flashlight = CreateDefaultSubobject<USpotLightComponent>("Flashlight");
	Flashlight->SetupAttachment(GetCapsuleComponent());
	Flashlight->SetIntensity(0.0f);
	Flashlight->SetAttenuationRadius(24.0f);
	Flashlight->SetDistanceFalloffScale(0.16f);
	Flashlight->SetInnerConeAngle(12.0f);
	Flashlight->SetOuterConeAngle(24.0f);

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>("WeaponMesh");
	WeaponMesh->SetupAttachmentToSocket(GetSkeletalMeshComponent(), HandSocketName, EAttachmentRule::KeepRelative);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetVisibility(false);   // 기본 큐브 메시가 보이지 않게

	Health = CreateDefaultSubobject<USurvivorHealthComponent>("Health");
	Stats = CreateDefaultSubobject<UStatComponent>("Stats");
	Inventory = CreateDefaultSubobject<UInventoryComponent>("Inventory");
	Weapon = CreateDefaultSubobject<UWeaponComponent>("Weapon");
	Interaction = CreateDefaultSubobject<UInteractionComponent>("Interaction");
	WeaponFeel = CreateDefaultSubobject<UWeaponFeelComponent>("WeaponFeel");
}

void ASurvivorCharacter::BeginPlay()
{
	Super::BeginPlay();
	GameTuningLua::Update();   // 처음이면 GameTuning.lua를 읽는다

	Health->OnDowned = [this]() { HandleDowned(); };
	Health->OnRevived = [this]() { HandleRevived(); };
	Health->OnDied = [this]() { HandleDied(); };
	Health->OnDamaged = [this](const FDamageInfo& Info) { HandleDamaged(Info); };
	Inventory->OnCurrentChanged = [this](ESlot Slot) { HandleCurrentSlotChanged(Slot); };

	// 부활 지점 = 시작 자리 (GameMode가 PlayerStart로 옮긴 뒤 BeginPlay가 불린다)
	SetRespawnPoint(GetActorLocation(), FRotator(0.0f, GetActorRotation().Yaw, 0.0f));

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		Movement->JumpZVelocity = std::sqrt(2.0f * Gravity * GameTuning::JumpHeight) * WorldToCm; // 이동 컴포넌트는 cm/s

	// 애님 그래프가 없으면 본 자세가 계산되지 않아 손 소켓이 원점(발밑)으로 잡힌다. 기본 자세로 한 번 계산해 둔다
	if (USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent())
		MeshComponent->RefreshAnimationPose();

	InitializeVisuals();

	// 기본 장비: 권총. 이전 맵에서 넘어온 인벤토리(RestoreTravelState)가 BeginPlay보다 먼저 들어올 수 있으므로
	// 보조 슬롯이 비어 있을 때만 준다. 그렇지 않으면 들고 온 근접무기가 권총으로 덮인다
	if (Inventory->GetSlot(ESlot::Secondary).IsEmpty())
	{
		Inventory->Give(MakeFullSlot(EItemId::Pistol), false);
		if (!Inventory->Select(ESlot::Secondary))
			HandleCurrentSlotChanged(Inventory->GetCurrentSlot());   // 이미 보조 슬롯이면 Select가 false라 직접 갱신
	}
	else
	{
		HandleCurrentSlotChanged(Inventory->GetCurrentSlot());
	}
}

void ASurvivorCharacter::OnRep_IntroLocked()
{
	if (!bIntroLocked)
	{
		if (UCoopGameInstance* Instance = Cast<UCoopGameInstance>(UGameplayStatics::GetGameInstance(GetWorld())))
			if (Instance->IsIntroPending()) Instance->FinishIntro();
	}
}

void ASurvivorCharacter::ApplySurvivorMaterialTuning()
{
	// FBX 임포트 머티리얼은 기본 Specular(1.0)가 강해 옷·피부가 번들거리므로 완화한다
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (!MeshComponent) return;

	USkeletalMesh* Mesh = MeshComponent->GetSkeletalMesh();
	if (!Mesh) return;

	const uint32 SlotCount = static_cast<uint32>(Mesh->GetMaterialSlots().Num());
	for (uint32 i = 0; i < SlotCount; ++i)
	{
		if (UMaterial* Mat = Cast<UMaterial>(Mesh->GetMaterial(i)))
		{
			Mat->SpecularColor = FVector(SurvivorSpecularFactor, SurvivorSpecularFactor, SurvivorSpecularFactor);
			Mat->SpecularFactor = SurvivorSpecularFactor;
			Mat->Shininess = SurvivorShininess;
		}
	}
}

void ASurvivorCharacter::SetSurvivorCharacterIndex(int32 Index)
{
	const int32 Normalized = ((Index % SurvivorCharacterCount) + SurvivorCharacterCount) % SurvivorCharacterCount;
	SurvivorCharacterIndex = Normalized;

	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	if (!MeshComponent) return;

	const char* Path = SurvivorMeshPaths[Normalized];
	USkeletalMesh* Mesh = UAssetManager::GetAssetByPath<USkeletalMesh>(Path);
	if (!Mesh)
	{
		KRS_LOG(Error, "Failed to load {} for ASurvivorCharacter", Path);
		return;
	}

	MeshComponent->SetSkeletalMesh(Mesh);
	// 새 FBX는 cm 단위로 임포트되므로 기존 월드 좌표(m)에 맞춘다.
	const float MeshScale = Normalized == 0 ? SurvivorMeshScale : SurvivorMeshScale * 0.01f;
	MeshComponent->SetRelativeScale3D(FVector(MeshScale, MeshScale, MeshScale));
	InitializeVisuals();
	MeshComponent->RefreshAnimationPose();
	KRS_LOG(Info, "[Debug] Survivor character -> {} ({})", Normalized, Path);
}

void ASurvivorCharacter::OnRep_SurvivorCharacterIndex()
{
	SetSurvivorCharacterIndex(SurvivorCharacterIndex);
}

const char* ASurvivorCharacter::GetAnimationBlueprintPath() const
{
	switch (SurvivorCharacterIndex)
	{
	case 1: return "Animations/Survivor/Coach/SurvivorAnimGraph.animblueprint";
	case 2: return "Animations/Survivor/Rochelle/SurvivorAnimGraph.animblueprint";
	case 3: return "Animations/Survivor/Ellis/SurvivorAnimGraph.animblueprint";
	default: return "Animations/Survivor/SurvivorAnimGraph.animblueprint";
	}
}

void ASurvivorCharacter::SetBaseMoveSpeeds(float Walk, float Crouch)
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !std::isfinite(Walk) || !std::isfinite(Crouch) ||
		Walk < 0.0f || Crouch < 0.0f) return;
	BaseMoveSpeed = Walk;
	BaseCrouchMoveSpeed = Crouch;
}

void ASurvivorCharacter::OnDebugCycleCharacter()
{
	if (GetWorld() && GetWorld()->HasAuthority())
		SetSurvivorCharacterIndex(SurvivorCharacterIndex + 1);
}

void ASurvivorCharacter::OnDebugKillTargetingSpecials()
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	int32 Killed = 0;
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			auto* Zombie = Cast<AZombieActor>(Actor);
			if (!Zombie || Zombie->GetClass() == AZombieActor::StaticClass() || Zombie->IsDead() || !Zombie->IsPooledActive())
				continue;
			if (Zombie->GetTarget() != this && !Zombie->IsPinning(this)) continue;
			Zombie->ApplyDamage(std::max(1, Zombie->GetHealth()) + 100000, this);
			++Killed;
		}
	}
	KRS_LOG(Info, "[Debug] Killed {} special zombies targeting {}", Killed, GetName());
}

void ASurvivorCharacter::OnDebugGiveWeapon(EItemId Item)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || !Inventory || IsSurvivorDead()) return;
	if (!GetItemDef(Item).IsGun() && !GetItemDef(Item).IsMelee()) return;
	const FInventorySlot Dropped = Inventory->Give(MakeFullSlot(Item), false);
	if (!Dropped.IsEmpty())
		APickupActor::SpawnDropped(World, GetActorLocation() + FVector(0.0f, 0.6f, 0.0f), Dropped);
	KRS_LOG(Info, "[Debug] Give weapon {} to {}", GetItemDef(Item).Name, GetName());
}

void ASurvivorCharacter::OnDebugTravel(const FString& MapPath)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || MapPath.empty()) return;
	auto* GameMode = Cast<AEscapeGameMode>(World->GetGameMode());
	if (GameMode && GameMode->IsRoundEnding()) return;
	KRS_LOG(Info, "[Debug] Travel to {}", MapPath);
	MulticastDebugTravel(MapPath);
}

void ASurvivorCharacter::MulticastDebugTravel_Implementation(FString MapPath)
{
	if (GetWorld() && !MapPath.empty()) UGameplayStatics::OpenLevel(GetWorld(), MapPath);
}

void ASurvivorCharacter::OnDebugHeal()
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !Health) return;
	Health->Heal(Health->GetMaxHealth());
}

void ASurvivorCharacter::OnDebugRevive()
{
	if (!GetWorld() || !GetWorld()->HasAuthority() || !Health) return;
	if (Health->IsDowned())
	{
		Health->Revive();
		Health->Heal(Health->GetMaxHealth());
	}
	else if (Health->IsDead())
	{
		KRS_LOG(Info, "[Debug] {} instant respawn", GetName());
		Respawn(RespawnLocation, RespawnRotation);
	}
}

void ASurvivorCharacter::OnDebugSetFinaleRadioSeconds(float Seconds)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;
	if (AHeliFinaleRadio* Radio = AHeliFinaleRadio::Find(*World)) Radio->DebugSetHoldoutSecondsLeft(Seconds);
	else KRS_LOG(Warning, "[Debug] No finale radio in this map");
}

void ASurvivorCharacter::InitializeVisuals()
{
	ApplySurvivorMaterialTuning();

	// 스켈레탈 메시가 준비된 뒤 소켓에 다시 붙인다 (TestCharacter와 같은 방식)
	if (WeaponMesh)
		WeaponMesh->SetupAttachmentToSocket(GetSkeletalMeshComponent(), HandSocketName, EAttachmentRule::KeepRelative);

	const char* AnimPath = GetAnimationBlueprintPath();
	UWorld* World = GetWorld();
	if (AnimPath && AnimPath[0] != '\0' && World && World->IsGameWorld())
	{
		if (USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent())
		{
			if (!MeshComponent->SetAnimBlueprint(AnimPath))
				KRS_LOG(Error, "Failed to assign anim blueprint to ASurvivorCharacter ({})", MeshComponent->GetAnimBlueprintError());
		}
	}
}

void ASurvivorCharacter::InitializeReplicatedPresentation()
{
	InitializeVisuals();
	WeaponFeel->InitializePresentation();
	Super::InitializeReplicatedPresentation();
}

void ASurvivorCharacter::SetCinematicHidden(bool bHidden)
{
	if (bCinematicHidden == bHidden) return;
	bCinematicHidden = bHidden;
	UpdateLocalPresentation(GetController() && GetController()->IsLocalController());
}

void ASurvivorCharacter::UpdateLocalPresentation(bool bLocalPlayer)
{
	const bool bFirstPerson = bLocalPlayer && DebugViewMode == 0 && !bPinnedView && !IsSurvivorDead();
	// 탈출 컷씬: 헬기에 탄 것으로 보고 3인칭 몸과 1인칭 모델을 모두 숨긴다
	const bool bHideBody = bFirstPerson || bCinematicHidden;
	if (USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent())
	{
		if (Mesh->IsHiddenInGame() != bHideBody) Mesh->SetHiddenInGame(bHideBody);
	}
	if (WeaponMesh && WeaponMesh->IsHiddenInGame() != bHideBody)
		WeaponMesh->SetHiddenInGame(bHideBody);
	WeaponFeel->SetFirstPersonVisible(bFirstPerson && !bCinematicHidden);
}

void ASurvivorCharacter::TickClientPresentation(float DeltaTime)
{
	TickCrouchTransition(DeltaTime);
	// 클라이언트 복제 액터는 Tick이 돌지 않으므로 여기서 붙잡힘 상태를 갱신한다.
	// 그래야 bPinnedView(3인칭 Orbit)와 붙잡힌 메시 정렬이 클라이언트에서도 적용된다 (몽타주는 서버만 재생)
	UpdateSpecialHold();
	FRotator AimRotation(NetworkFlashlightPitch, GetActorRotation().Yaw, 0.0f);
	if (const APlayerController* PC = GetController())
	{
		UpdateCameraLocation();
		if (PC->IsLocalController()) AimRotation = PC->ControlRotation;
	}
	UpdateFlashlight(DeltaTime, NetworkFlashlightMoveSpeed, AimRotation);
	Weapon->TickClientPresentation(DeltaTime);
	WeaponFeel->TickClientPresentation(DeltaTime);
}

void ASurvivorCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	GameTuningLua::Update();   // 에디터 플레이 중 GameTuning.lua를 저장하면 0.5초 안에 다시 읽는다
	if (GetWorld() && GetWorld()->HasAuthority())
	{
		TickAugmentOffer(DeltaTime);
		TickPeriodicAugments(DeltaTime);
		if (RestoredAugmentSyncDelay >= 0.0f)
		{
			RestoredAugmentSyncDelay -= DeltaTime;
			if (RestoredAugmentSyncDelay < 0.0f && GetWorld()->IsNetServer() && GetController() && !GetController()->IsLocalController())
			{
				// 하나씩 "획득"으로 보내면 클라이언트 OwnedAugments가 서버와 같아진다
				for (EEscapeAugment Augment : OwnedAugments)
					ClientAugmentState(0, 0, 0, 0, 0, static_cast<int32>(Augment), 0);
			}
		}
	}
	HitSlowTimeLeft = std::max(0.0f, HitSlowTimeLeft - DeltaTime);
	StaggerTimeLeft = std::max(0.0f, StaggerTimeLeft - DeltaTime);
	UpdateSpecialHold();

	// 사망: RespawnDelay 뒤 부활 지점에서 다시 시작한다
	if (RespawnTimeLeft > 0.0f && GetLifeState() == ELifeState::Dead)
	{
		RespawnTimeLeft -= DeltaTime;
		if (RespawnTimeLeft <= 0.0f)
		{
			KRS_LOG(Info, "[Survivor] {} respawn", GetName());
			Respawn(RespawnLocation, RespawnRotation);
		}
	}

	// 캡슐은 항상 세워 둔다. PlayerStart가 없으면 GameMode가 기울어진 메인 카메라 방향으로 스폰하므로 Yaw만 남긴다
	if (USceneComponent* Root = GetRootComponent())
	{
		const FRotator Rotation = GetActorRotation();
		if (Rotation.Pitch != 0.0f || Rotation.Roll != 0.0f)
		{
			Root->SetWorldRotation(FRotator(0.0f, Rotation.Yaw, 0.0f), false, ETeleportType::TeleportPhysics);
			// Possess 때 그 기울어진 회전이 ControlRotation으로 복사되므로 시점도 수평으로 맞춘다
			if (APlayerController* PC = GetController())
				PC->ControlRotation = FRotator(0.0f, Rotation.Yaw, 0.0f);
		}
	}

	UpdateLocalPresentation(GetController() && GetController()->IsLocalController());

	// 낙하 피해용: 공중에 있는 동안 아래 방향 속도를 기록한다
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (Movement->IsFalling())
			LastFallSpeed = std::max(0.0f, -Movement->Velocity.Z);
		else
			LastFallSpeed = 0.0f;   // Landed가 이미 썼거나, 순간이동 등으로 착지 없이 바닥에 선 경우
	}

	// 디버그 비행: 중력을 끄고 Q/E 입력으로 상하 속도를 정한다
	if (bDebugFly)
	{
		if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		{
			constexpr float DebugFlySpeed = 6.0f;
			Movement->SetMovementMode(ECharacterMovementMode::Falling);
			Movement->Velocity.Z = DebugFlyInput * DebugFlySpeed;
		}
	}

	UpdateMovementSpeed();
	TickCrouchTransition(DeltaTime);
	UpdateCameraLocation();
	const APlayerController* PC = GetController();
	const FVector Velocity = GetVelocity();
	UpdateFlashlight(DeltaTime, FVector(Velocity.X, Velocity.Y, 0.0f).Size(),
		PC ? PC->ControlRotation : GetActorRotation());
	UpdateAnimationVariables(DeltaTime);
}

void ASurvivorCharacter::ToggleDebugMode()
{
	bDebugFly = !bDebugFly;
	DebugFlyInput = 0.0f;
	if (Health) Health->SetGodMode(bDebugFly);
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		if (bDebugFly)
		{
			DebugSavedGravityScale = Movement->GravityScale;
			DebugSavedAirControl = Movement->AirControl;
			Movement->GravityScale = 0.0f;
			Movement->AirControl = 1.0f;
			Movement->SetMovementMode(ECharacterMovementMode::Falling);
		}
		else
		{
			Movement->GravityScale = DebugSavedGravityScale;
			Movement->AirControl = DebugSavedAirControl;
		}
	}
	KRS_LOG(Info, "[Debug] god mode + fly {}", bDebugFly ? "ON" : "OFF");
}

void ASurvivorCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	bUsedAugmentAirJump = false;

	const float FallSpeed = LastFallSpeed;
	LastFallSpeed = 0.0f;
	if (GetLifeState() == ELifeState::Dead) return;
	if (FallSpeed >= GameTuning::FallDamageMinSpeed)
	{
		const float Damage = (FallSpeed - GameTuning::FallDamageMinSpeed) * GameTuning::FallDamagePerSpeed;
		if (Damage > 0.0f)
			Health->ApplyDamage(FDamageInfo{ Damage, EDamageSource::Fall, this });
	}
}

// ---------------- 입력 ----------------

void ASurvivorCharacter::OnPrimary(bool bDown)
{
	if (!bDown)
	{
		// 떼기는 상태와 관계없이 항상 전달한다
		Weapon->SetTrigger(false);
		Interaction->Release(KeyLButton);
		return;
	}

	// 빈사: 보조 무기(또는 임시 권총) 발사만 가능
	if (GetLifeState() == ELifeState::Downed)
	{
		if (!Interaction->IsBusy() && !Inventory->IsSwitching())
			Weapon->SetTrigger(true);
		return;
	}

	if (!CanAct()) return;

	const FItemDef& Def = GetItemDef(Inventory->GetCurrent().Id);
	if (Def.IsGun() || Def.IsMelee())
		Weapon->SetTrigger(true);
	else if (Def.IsHealItem())
		UseHealItemOnSelf();
}

void ASurvivorCharacter::OnSecondary(bool bDown)
{
	if (!bDown)
	{
		Interaction->Release(KeyRButton);
		return;
	}
	if (!CanAct()) return;   // 빈사 중 밀치기 불가

	const FItemDef& Def = GetItemDef(Inventory->GetCurrent().Id);
	if (Def.IsHealItem())
	{
		ASurvivorCharacter* Target = TraceSurvivor(GameTuning::InteractTraceDistance);
		if (Target && Target->GetLifeState() == ELifeState::Alive)
		{
			// 건네주기 실패(동료 슬롯이 참)면 아무 일도 일어나지 않는다
			UseHealItemOnTarget(Target);
			return;
		}
	}
	Weapon->TryShove();
}

void ASurvivorCharacter::OnInteract(bool bDown)
{
	if (!bDown)
	{
		Interaction->Release(KeyE);
		return;
	}
	if (GetLifeState() == ELifeState::Downed)
	{
		UseSelfRevive();
		return;
	}
	if (!CanAct()) return;

	AActor* Target = TraceInteractTarget(GameTuning::InteractTraceDistance);
	if (!Target) return;

	if (AInteractableActor* Interactable = Cast<AInteractableActor>(Target))
	{
		if (Interactable->IsInUse()) return;

		FInteraction Info;
		if (!Interactable->GetInteraction(this, Info)) return;
		Info.Target = Interactable;

		// 한 번에 한 사람만: 시작하면 점유, 끝나거나 취소되면 해제
		// (Duration 0이면 Begin 안에서 바로 OnComplete가 불리므로 Begin 전에 점유한다)
		std::function<void()> OriginalComplete = std::move(Info.OnComplete);
		std::function<void()> OriginalCancel = std::move(Info.OnCancel);
		Info.OnComplete = [Interactable, OriginalComplete]()
		{
			Interactable->SetCurrentUser(nullptr);   // 완료 콜백이 액터를 지울 수 있으니 먼저 해제
			if (OriginalComplete) OriginalComplete();
		};
		Info.OnCancel = [Interactable, OriginalCancel]()
		{
			Interactable->SetCurrentUser(nullptr);
			if (OriginalCancel) OriginalCancel();
		};

		Interactable->SetCurrentUser(this);
		Interaction->Begin(Info, KeyE);
		return;
	}

	if (ASurvivorCharacter* Teammate = Cast<ASurvivorCharacter>(Target))
	{
		FInteraction Info;
		if (!Teammate->MakeReviveInteraction(this, Info)) return;
		Teammate->GetHealth()->SetBeingRevived(true);   // 일으키는 동안 빈사 체력 감소 정지
		Interaction->Begin(Info, KeyE);
	}
}

void ASurvivorCharacter::OnReload()
{
	// 빈사 중에도 재장전은 가능
	if (GetLifeState() == ELifeState::Downed)
	{
		if (!Interaction->IsBusy() && !Inventory->IsSwitching())
			Weapon->Reload();
		return;
	}
	if (!CanAct()) return;
	Weapon->Reload();
}

void ASurvivorCharacter::OnCrouch(bool bDown)
{
	if (bDown && !CanAct()) return;
	SetCrouchTarget(bDown);
}

void ASurvivorCharacter::SetCrouchTarget(bool bDown)
{
	if (bDown == bCrouching) return;
	bCrouching = bDown;
	CrouchStartBlend = CrouchBlend;
	CrouchTimeLeft = CrouchTransitionDuration;
}

void ASurvivorCharacter::TickCrouchTransition(float DeltaTime)
{
	if (CrouchTimeLeft <= 0.0f || DeltaTime <= 0.0f) return;
	CrouchTimeLeft = FMath::Max(0.0f, CrouchTimeLeft - DeltaTime);
	const float Progress = 1.0f - CrouchTimeLeft / CrouchTransitionDuration;
	const float Target = bCrouching ? 1.0f : 0.0f;
	// 양 끝의 기울기가 0인 곡선으로 눈높이와 사격 보너스를 함께 바꾼다.
	CrouchBlend = FMath::CubicInterp(CrouchStartBlend, 0.0f, Target, 0.0f, Progress);
	if (const UWorld* World = GetWorld(); World && World->HasAuthority())
	{
		if (CrouchBlend > 0.0f)
			Stats->AddModifier(EStatSource::Crouch, EStat::Spread, GameTuning::CrouchSpreadBonus * CrouchBlend);
		else
			Stats->RemoveSource(EStatSource::Crouch);
	}
}

void ASurvivorCharacter::ResetCrouch()
{
	bCrouching = false;
	CrouchBlend = 0.0f;
	CrouchTimeLeft = 0.0f;
	Stats->RemoveSource(EStatSource::Crouch);
}

void ASurvivorCharacter::OnToggleDebugView()
{
	DebugViewMode = (DebugViewMode + 1) % 3;

	const bool bOrbit = (DebugViewMode == 2);
	bUseControllerRotationYaw = !bOrbit;
	if (Camera)
	{
		Camera->bUsePawnControlRotation = !bOrbit;
		if (bOrbit)
		{
			// Orbit 진입 시 캐릭터 정면이 바로 보이도록 각도 초기화
			DebugOrbitYaw = 180.0f;
			DebugOrbitPitch = -10.0f;
		}
		else
		{
			Camera->SetRelativeRotation(FRotator(0.0f, 0.0f, 0.0f));
		}
	}

	UpdateLocalPresentation(GetController() && GetController()->IsLocalController());
	UpdateCameraLocation();
}

void ASurvivorCharacter::AddOrbitInput(float DeltaYaw, float DeltaPitch)
{
	if (IsSurvivorDead() || bPinnedView)
	{
		DeathOrbitRotation.Yaw = FMath::NormalizeAxis(DeathOrbitRotation.Yaw + DeltaYaw * OrbitSensitivity);
		DeathOrbitRotation.Pitch = std::clamp(DeathOrbitRotation.Pitch + DeltaPitch * OrbitSensitivity, -75.0f, 80.0f);
		return;
	}

	if (DebugViewMode != 2) return;
	DebugOrbitYaw += DeltaYaw * OrbitSensitivity;
	DebugOrbitPitch = std::clamp(DebugOrbitPitch + DeltaPitch * OrbitSensitivity, -75.0f, 65.0f);
	UpdateCameraLocation();
}

void ASurvivorCharacter::OnDebugToggleZombieFreeze()
{
	AZombieActor::bDebugFreezeAI = !AZombieActor::bDebugFreezeAI;
	KRS_LOG(Info, "[Debug] Zombie freeze {}", AZombieActor::bDebugFreezeAI ? "ON" : "OFF");
}

void ASurvivorCharacter::OnDebugSpawnZombie(UClass* ZombieClass)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority()) return;

	// 조준한 곳(최대 15m)의 바닥·벽 바로 앞에 세운다. 아무것도 없으면 정면 8m, 발 높이
	constexpr float MaxDistance = 15.0f;
	constexpr float WallGap = 0.6f;          // 벽에 박히지 않게 레이를 이만큼 되돌린다 (좀비 캡슐 반지름 정도)
	constexpr float ZombieHalfHeight = 1.0f; // 좀비 캡슐 절반 높이 (CapsuleComponent 기본값)
	const FVector Origin = GetAimOrigin();
	const FVector Direction = GetAimDirection();
	FVector Location = Origin + Direction * 8.0f;
	Location.Z = GetActorLocation().Z;

	FHitResult Hit;
	const FRay Ray{ Origin, Direction };
	if (World->RaycastSingle(Ray, Hit, MaxDistance, ECollisionChannel::Visibility, FCollisionQueryParams(this)))
	{
		const float Back = std::min(WallGap, Hit.Distance);
		Location = Hit.ImpactPoint - Direction * Back;
		Location.Z = std::max(Location.Z, Hit.ImpactPoint.Z) + ZombieHalfHeight + 0.05f;
	}

	// 생존자를 바라보게 한다
	FVector ToPlayer = GetActorLocation() - Location;
	ToPlayer.Z = 0.0f;
	const float Yaw = FMath::RadiansToDegrees(std::atan2(ToPlayer.Y, ToPlayer.X));
	const FTransform SpawnTransform(FRotator(0.0f, Yaw, 0.0f), Location);
	AActor* Zombie = World->SpawnActor(ZombieClass ? ZombieClass : AZombieActor::StaticClass(), NAME_None, &SpawnTransform);
	KRS_LOG(Info, "[Debug] Spawn zombie {} at ({:.1f}, {:.1f}, {:.1f})",
		Zombie ? Zombie->GetName() : FString("FAILED"), Location.X, Location.Y, Location.Z);
}

float ASurvivorCharacter::GetEyeHeight() const
{
	if (GetLifeState() == ELifeState::Downed) return DownedEyeHeight;
	return FMath::Lerp(StandEyeHeight, CrouchEyeHeight, CrouchBlend);
}

void ASurvivorCharacter::RecordZombieKill(bool bSpecial, bool bMelee)
{
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	if (bSpecial) ++StatSpecialKills;
	else ++StatCommonKills;
	if (bMelee) ++StatMeleeKills;
}

float ASurvivorCharacter::GetJockeyRideNeckHeight() const
{
	// L4D2 survivor_ridden 자세 첫 프레임의 ValveBiped.Bip01_Neck1 높이(인치 × 0.0254).
	// 키 큰 Coach는 자키가 높이, 작은 Rochelle은 낮게 앉는다
	static constexpr float NeckHeights[SurvivorCharacterCount] = {
		1.476f,   // Nick
		1.549f,   // Coach
		1.308f,   // Rochelle
		1.407f,   // Ellis
	};
	const int32 Index = ((SurvivorCharacterIndex % SurvivorCharacterCount) + SurvivorCharacterCount) % SurvivorCharacterCount;
	return NeckHeights[Index];
}

void ASurvivorCharacter::LaunchCharacter(const FVector& Direction, float Strength)
{
	if (bHeldBySpecial || IsPinnedBySpecialZombie()) return;
	Super::LaunchCharacter(Direction, Strength);
}

void ASurvivorCharacter::UpdateHeldMeshAlignment(const AZombieActor* Holder)
{
	USkeletalMeshComponent* MyMesh = GetSkeletalMeshComponent();
	if (!MyMesh) return;
	const USkeletalMeshComponent* HolderMesh = (Holder && Holder->AlignsVictimMeshToSelf()) ? Holder->GetSkeletalMeshComponent() : nullptr;
	if (!HolderMesh)
	{
		if (bMeshAlignedToHolder)
		{
			MyMesh->SetRelativeLocation(MeshRelativeLocationBeforeHold);
			MyMesh->SetRelativeRotation(MeshRelativeRotationBeforeHold);
			bMeshAlignedToHolder = false;
		}
		return;
	}
	if (!bMeshAlignedToHolder)
	{
		MeshRelativeLocationBeforeHold = MyMesh->GetRelativeLocation();
		MeshRelativeRotationBeforeHold = MyMesh->GetRelativeRotation();
		bMeshAlignedToHolder = true;
	}
	// L4D2 차저 짝 애니메이션(Charger_Carried·Charger_pounded)은 차저 원점을 기준으로 만들어졌다.
	// 캡슐은 그대로 두고 메시만 차저 메시의 원점(발밑)과 방향에 겹쳐 그리면 팔에 들린 위치가 맞는다
	const float ActorYaw = GetActorRotation().Yaw;
	const FQuat ActorYawQuat = FRotator(0.0f, ActorYaw, 0.0f).Quaternion();
	FVector Local = ActorYawQuat.Inverse().RotateVector(HolderMesh->GetWorldLocation() - GetActorLocation());
	Local.Z = MeshRelativeLocationBeforeHold.Z;   // 높이는 자기 캡슐 바닥에 둔다 (좀비마다 메시 높이 보정이 조금씩 다르다)
	MyMesh->SetRelativeLocation(Local);
	MyMesh->SetRelativeRotation(FRotator(0.0f, HolderMesh->GetWorldRotation().Yaw - ActorYaw + MeshRelativeRotationBeforeHold.Yaw + Holder->GetVictimMeshYawOffset(), 0.0f));
}

void ASurvivorCharacter::ApplyStagger(float Duration)
{
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	StaggerTimeLeft = std::max(StaggerTimeLeft, Duration);
}

void ASurvivorCharacter::UpdateSpecialHold()
{
	// 붙잡은 특수 좀비를 찾는다. 좀비의 붙잡은 대상(PinnedTargetNetActorId)은 복제되므로 클라이언트도 같은 답을 얻는다
	const AZombieActor* Holder = nullptr;
	if (UWorld* World = GetWorld(); World && World->GetPersistentLevel())
	{
		for (AActor* Actor : World->GetPersistentLevel()->GetActors())
		{
			const AZombieActor* Zombie = Cast<AZombieActor>(Actor);
			if (Zombie && Zombie->IsPinning(this)) { Holder = Zombie; break; }
		}
	}
	bHeldBySpecial = Holder != nullptr && GetLifeState() != ELifeState::Dead;
	UpdateHeldMeshAlignment(bHeldBySpecial ? Holder : nullptr);

	// 붙잡힌 자세(헌터에게 깔림, 혀에 끌려감, 차저에게 들림, 자키에게 올라타짐)는 서버가 전신 몽타주로 재생한다.
	// 몽타주 상태가 복제되므로 모든 클라이언트에 같은 자세가 보인다
	if (!GetWorld() || !GetWorld()->HasAuthority()) return;
	const char* Pose = bHeldBySpecial ? Holder->GetVictimPoseMontage() : nullptr;
	FString Wanted = Pose ? FString(Pose) : FString();
	// 좀비는 공용 경로(Animations/Survivor/Victim_*.animmontage)를 준다. 캐릭터마다 뼈대 루트 스케일이 달라
	// (닉 1, 코치·엘리스·로셸 100) 자기 뼈대로 변환한 캐릭터 폴더의 몽타주를 쓴다
	constexpr const char* SurvivorAnimRoot = "Animations/Survivor/";
	constexpr const char* CharacterNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };
	if (!Wanted.empty() && SurvivorCharacterIndex >= 0 && SurvivorCharacterIndex < 4 && Wanted.rfind(SurvivorAnimRoot, 0) == 0)
		Wanted.insert(std::char_traits<char>::length(SurvivorAnimRoot), FString(CharacterNames[SurvivorCharacterIndex]) + "/");
	if (Wanted == VictimPoseMontage) return;
	auto* Anim = Cast<UAnimGraphInstance>(GetSkeletalMeshComponent() ? GetSkeletalMeshComponent()->GetAnimInstance() : nullptr);
	if (Anim)
	{
		Anim->StopMontage("UpperBody");
		if (Wanted.empty()) Anim->StopMontage("FullBody");
	}
	if (!Wanted.empty())
	{
		if (Weapon) Weapon->SetAiming(false);
		if (Interaction && Interaction->IsBusy()) Interaction->Cancel();
		PlayAnimMontage(Wanted);
	}
	VictimPoseMontage = Wanted;
}

AZombieActor* ASurvivorCharacter::FindSpecialHolder() const
{
	UWorld* World = GetWorld();
	if (!World || !World->GetPersistentLevel()) return nullptr;
	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		AZombieActor* Zombie = Cast<AZombieActor>(Actor);
		if (Zombie && Zombie->IsPinning(this)) return Zombie;
	}
	return nullptr;
}

bool ASurvivorCharacter::IsPinnedBySpecialZombie() const
{
	return FindSpecialHolder() != nullptr;
}

void ASurvivorCharacter::UpdateCameraLocation()
{
	if (!Camera) return;

	// 특수 좀비에게 붙잡혀 조작할 수 없는 동안은 3인칭 Orbit 카메라로 본다 (CalcCamera에서 계산).
	// 끌려가거나 눌린 자기 몸과 주변을 마우스로 둘러볼 수 있어야 상황을 안다
	APlayerController* LocalPC = GetController();
	const bool bLocalPlayer = LocalPC && LocalPC->IsLocalController();
	const bool bPinnedNow = bLocalPlayer && bHeldBySpecial && !IsSurvivorDead();
	if (bPinnedNow != bPinnedView)
	{
		bPinnedView = bPinnedNow;
		// 붙잡힌 순간 보던 방향 뒤에서 시작한다. 좀비가 몸을 돌려도 카메라가 같이 돌지 않게 월드 Yaw로 둔다
		if (bPinnedView)
			DeathOrbitRotation = FRotator(DeathOrbitStartRotation.Pitch, LocalPC->ControlRotation.Yaw, 0.0f);
		UpdateLocalPresentation(bLocalPlayer);
	}

	if (DebugViewMode == 2)
	{
		// 캐릭터 가슴 높이를 중심으로 Orbit 각도에 따라 카메라 위치·방향 계산
		const FVector Focus(0.0f, 0.0f, GetEyeHeight() + DebugOrbitFocusZOffset);
		const FRotator OrbitRot(DebugOrbitPitch, DebugOrbitYaw, 0.0f);
		const FVector Forward = OrbitRot.Quaternion().RotateVector(FVector(1.0f, 0.0f, 0.0f));
		Camera->SetRelativeLocation(Focus - Forward * DebugOrbitDistance);
		Camera->SetRelativeRotation(OrbitRot);
		return;
	}

	FVector Location(0.0f, 0.0f, GetEyeHeight());
	if (DebugViewMode == 1) Location += DebugThirdPersonOffset;
	Camera->SetRelativeLocation(Location);

	// CameraComponent의 bUsePawnControlRotation은 렌더링 POV만 바꾸므로,
	// Camera에 붙은 1인칭 ViewModel·총구 화염도 상하 시점(Pitch)을 따라가도록 회전을 동기화한다
	float Pitch = 0.0f;
	if (APlayerController* PC = GetController())
		Pitch = PC->ControlRotation.Pitch;
	Camera->SetRelativeRotation(FRotator(Pitch, 0.0f, 0.0f));
}

void ASurvivorCharacter::OnAim(bool bDown)
{
	// 토글: 휠 클릭할 때마다 정조준을 켜고 끈다. 버튼을 놓는 건 무시한다
	if (!bDown) return;
	if (Weapon->IsAiming())
	{
		Weapon->SetAiming(false);
		return;
	}
	if (!CanAct()) return;
	Weapon->SetAiming(true);
}

void ASurvivorCharacter::OnSelectSlot(int32 Index)
{
	if (!CanAct()) return;
	if (Index < 0 || Index >= static_cast<int32>(ESlot::Count)) return;
	Inventory->Select(static_cast<ESlot>(Index));
}

void ASurvivorCharacter::OnWheel(int32 Direction)
{
	if (!CanAct() || Direction == 0) return;
	Inventory->SelectNext(Direction);
}

void ASurvivorCharacter::OnLastSlot()
{
	if (!CanAct()) return;
	Inventory->SelectLast();
}

void ASurvivorCharacter::OnToggleFlashlight()
{
	if (GetLifeState() != ELifeState::Dead) bFlashlightOn = !bFlashlightOn;
}

void ASurvivorCharacter::UpdateFlashlight(float DeltaTime, float HorizontalSpeed, const FRotator& AimRotation)
{
	const bool bActive = bFlashlightOn && GetLifeState() != ELifeState::Dead;
	Flashlight->SetIntensity(bActive ? 3.5f : 0.0f);
	if (!bActive)
	{
		FlashlightSway = 0.0f;
		FlashlightPhase = 0.0f;
		return;
	}

	// 실제 수평 이동 속도에 비례해 빛이 흔들리고, 멈추면 조준 방향으로 부드럽게 돌아온다.
	const float TargetSway = std::clamp(HorizontalSpeed / 3.0f, 0.0f, 1.0f);
	FlashlightSway += (TargetSway - FlashlightSway) * (1.0f - std::exp(-12.0f * DeltaTime));
	FlashlightPhase = std::fmod(FlashlightPhase + 6.0f * DeltaTime, 2.0f * PI);
	const float SwayPitch = std::cos(2.0f * FlashlightPhase) * FlashlightSway * 1.5f;
	const float SwayYaw = std::sin(FlashlightPhase) * FlashlightSway * 2.0f;
	const FVector Origin = GetActorLocation() + FVector(0.0f, 0.0f, GetEyeHeight());
	const FRotator BeamRotation(AimRotation.Pitch + SwayPitch, AimRotation.Yaw + SwayYaw, AimRotation.Roll);
	Flashlight->SetWorldLocationAndRotation(Origin, BeamRotation, false);
}

// ---------------- 조회 ----------------

FVector ASurvivorCharacter::GetAimOrigin() const
{
	// F5 확인용 3인칭·Orbit에서도 사격·상호작용은 눈 위치에서 나간다
	if (DebugViewMode != 0 || bPinnedView || !Camera)
		return GetActorLocation() + FVector(0.0f, 0.0f, GetEyeHeight());
	return Camera->GetWorldLocation();
}

FVector ASurvivorCharacter::GetAimDirection() const
{
	// 카메라 뷰 회전 = 컨트롤러 ControlRotation (bUsePawnControlRotation)
	if (const APlayerController* PC = GetController())
		return PC->ControlRotation.Quaternion().GetForwardVector();
	if (Camera)
		return FQuat(Camera->GetWorldRotation()).GetForwardVector();
	return GetActorQuat().GetForwardVector();
}

ASurvivorCharacter* ASurvivorCharacter::TraceSurvivor(float MaxDistance) const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	// 캡슐(Pawn 프로필)은 Visibility를 무시하므로 Pawn 채널로 쏜다. 벽·좀비도 막는다
	FHitResult Hit;
	const FRay Ray{ GetAimOrigin(), GetAimDirection() };
	if (!World->RaycastSingle(Ray, Hit, MaxDistance, ECollisionChannel::Pawn, FCollisionQueryParams(this)))
		return nullptr;
	if (!Hit.HitComponent) return nullptr;
	return Cast<ASurvivorCharacter>(Hit.HitComponent->GetOwner());
}

AActor* ASurvivorCharacter::TraceInteractTarget(float MaxDistance) const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	const FRay Ray{ GetAimOrigin(), GetAimDirection() };
	const FCollisionQueryParams Params(this);

	// 픽업·물체는 Visibility에만 Block, 생존자 캡슐은 Pawn에만 Block이라 두 번 쏘고 가까운 쪽을 고른다
	FHitResult VisibilityHit;
	FHitResult PawnHit;
	const bool bVisibilityHit = World->RaycastSingle(Ray, VisibilityHit, MaxDistance, ECollisionChannel::Visibility, Params)
		&& VisibilityHit.HitComponent;
	const bool bPawnHit = World->RaycastSingle(Ray, PawnHit, MaxDistance, ECollisionChannel::Pawn, Params)
		&& PawnHit.HitComponent;

	if (bVisibilityHit && bPawnHit)
	{
		const FHitResult& Nearest = VisibilityHit.Distance <= PawnHit.Distance ? VisibilityHit : PawnHit;
		return Nearest.HitComponent->GetOwner();
	}
	if (bVisibilityHit) return VisibilityHit.HitComponent->GetOwner();
	if (bPawnHit) return PawnHit.HitComponent->GetOwner();
	return nullptr;
}

const AInteractableActor* ASurvivorCharacter::FindAvailableInteractable() const
{
	const UWorld* World = GetWorld();
	if (!World || World->IsPaused() || !CanAct()) return nullptr;

	if (World->IsNetClient())
	{
		const FReplicationManager* Replication = World->GetReplicationManager();
		if (!Replication) return nullptr;
		// 문 거리와 점유 상태는 서버에서 이미 확인했다.
		const auto* Target = Cast<AInteractableActor>(Replication->FindActorByNetId(NetworkAimInteractableId));
		if (!Target || World->IsPendingDestroy(Target)) return nullptr;
		if (const auto* Pickup = Cast<APickupActor>(Target); Pickup && !Pickup->CanInteract(*this)) return nullptr;
		return Target;
	}

	const auto* Target = Cast<AInteractableActor>(TraceInteractTarget(GameTuning::InteractTraceDistance));
	return Target && !World->IsPendingDestroy(Target) && Target->CanInteract(*this) ? Target : nullptr;
}

void ASurvivorCharacter::Jump()
{
	if (!CanJump()) return;
	if (!IsFalling())
	{
		Super::Jump();
		return;
	}
	if (GetCharacterMovement()->DoJump(true))
	{
		bUsedAugmentAirJump = true;
		LastFallSpeed = 0.0f;
	}
}

bool ASurvivorCharacter::CanJump() const
{
	if (IsInputLocked()) return false;
	if (GetLifeState() != ELifeState::Alive) return false;
	if (Interaction && Interaction->IsBusy()) return false;
	return Super::CanJump() || (IsFalling() && HasAugment(EEscapeAugment::DoubleJump) && !bUsedAugmentAirJump);
}

bool ASurvivorCharacter::CanAct() const
{
	if (IsInputLocked()) return false;
	if (GetLifeState() != ELifeState::Alive) return false;
	if (Interaction && Interaction->IsBusy()) return false;
	if (Inventory && Inventory->IsSwitching()) return false;
	return true;
}

ELifeState ASurvivorCharacter::GetLifeState() const
{
	return Health ? Health->GetState() : ELifeState::Alive;
}

bool ASurvivorCharacter::IsLowHealth() const
{
	return Health && Health->GetState() == ELifeState::Alive &&
		Health->GetTotalHealth() < GameTuning::LowHealthThreshold;
}

bool ASurvivorCharacter::ShouldShowHealthEffects() const
{
	return GetLifeState() == ELifeState::Downed || IsLowHealth();
}

bool ASurvivorCharacter::IsSurvivorDead() const
{
	return GetLifeState() == ELifeState::Dead;
}

void ASurvivorCharacter::TakeZombieDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	ApplyZombieDamage(DamageAmount, DamageInstigator, false);
}

void ASurvivorCharacter::TakeZombieMeleeDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	ApplyZombieDamage(DamageAmount, DamageInstigator, true);
}

void ASurvivorCharacter::ApplyZombieDamage(int32 DamageAmount, AActor* DamageInstigator, bool bMelee)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || !Health || DamageAmount <= 0) return;
	Health->ApplyDamage(FDamageInfo{ static_cast<float>(DamageAmount), EDamageSource::Zombie, DamageInstigator, bMelee });
}

bool ASurvivorCharacter::MakeReviveInteraction(ASurvivorCharacter* Reviver, FInteraction& OutInteraction)
{
	if (!Health || !Health->IsDowned()) return false;
	if (Health->IsBeingRevived()) return false;   // 이미 다른 동료가 일으키는 중
	if (Reviver == this) return false;

	USurvivorHealthComponent* DownedHealth = Health;
	OutInteraction = FInteraction();
	OutInteraction.Target = this;
	OutInteraction.Text = "일으키는 중";
	OutInteraction.Icon = EInteractionIcon::Medical;
	OutInteraction.Duration = Reviver && Reviver->HasAugment(EEscapeAugment::Mercy) ? 1.0f : GameTuning::ReviveTime;
	OutInteraction.bCancelOnZombieHit = false;
	OutInteraction.OnComplete = [DownedHealth]()
	{
		DownedHealth->SetBeingRevived(false);
		if (DownedHealth->IsDowned())   // 그사이 사망했으면 무시
			DownedHealth->Revive();
	};
	OutInteraction.OnCancel = [DownedHealth]()
	{
		DownedHealth->SetBeingRevived(false);
	};
	// SetBeingRevived(true)는 Begin 직전에 호출한 쪽(OnInteract)이 한다
	return true;
}

void ASurvivorCharacter::Respawn(const FVector& Location, const FRotator& Rotation)
{
	StopRagdoll();

	if (USceneComponent* Root = GetRootComponent())
		Root->SetWorldLocationAndRotation(Location, FRotator(0.0f, Rotation.Yaw, 0.0f), false, ETeleportType::TeleportPhysics);
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
		Movement->StopMovementImmediately();
	if (APlayerController* PC = GetController())
		PC->ControlRotation = Rotation;

	LastFallSpeed = 0.0f;
	bUsedAugmentAirJump = false;
	HealingFactorElapsed = 0.0f;
	AmmoSupplyElapsed = 0.0f;
	RespawnTimeLeft = 0.0f;
	HitSlowTimeLeft = 0.0f;
	ResetCrouch();

	Interaction->Cancel();
	Weapon->SetTrigger(false);
	Weapon->SetAiming(false);
	Weapon->SetDownedPistol(false);
	Stats->ClearAll();
	for (EEscapeAugment Augment : OwnedAugments) ApplyAugment(Augment);
	Inventory->Clear();
	Health->ResetForRespawn();

	// 기본 장비: 권총
	Inventory->Give(MakeFullSlot(EItemId::Pistol), false);
	if (!Inventory->Select(ESlot::Secondary))
		HandleCurrentSlotChanged(Inventory->GetCurrentSlot());
}

// ---------------- 상태 전환 ----------------

void ASurvivorCharacter::HandleDowned()
{
	CloseAugmentOffer();
	Interaction->Cancel();
	Weapon->SetTrigger(false);
	Weapon->SetAiming(false);
	ResetCrouch();

	const FInventorySlot& Secondary = Inventory->GetSlot(ESlot::Secondary);
	if (Secondary.IsEmpty() || GetItemDef(Secondary.Id).IsMelee())
	{
		Weapon->SetDownedPistol(true);
		UpdateWeaponAugments(EItemId::Pistol);
		ApplyHeldItem(EItemId::Pistol);
	}
	else if (Inventory->GetCurrentSlot() != ESlot::Secondary)
	{
		Inventory->Select(ESlot::Secondary);
	}
}

void ASurvivorCharacter::HandleRevived()
{
	Weapon->SetDownedPistol(false);
	HandleCurrentSlotChanged(Inventory->GetCurrentSlot());   // 임시 권총 메시를 원래 물건으로 되돌린다
}

void ASurvivorCharacter::HandleDied()
{
	bFlashlightOn = false;
	CloseAugmentOffer();
	Interaction->Cancel();
	Weapon->SetTrigger(false);
	Weapon->SetAiming(false);
	Weapon->SetDownedPistol(false);
	ResetCrouch();
	LastFallSpeed = 0.0f;

	StartRagdoll();
	if (auto* Anim = Cast<UAnimGraphInstance>(GetSkeletalMeshComponent()->GetAnimInstance()))
		Anim->StopMontage("", 0.0f);
	DeathOrbitRotation = DeathOrbitStartRotation;

	Inventory->Clear();
	Stats->ClearAll();
	RespawnTimeLeft = GameTuning::RespawnDelay;
}

void ASurvivorCharacter::HandleDamaged(const FDamageInfo& Info)
{
	Interaction->NotifyDamaged(Info);

	if (Info.Source == EDamageSource::Zombie)
	{
		// 중첩 없이 남은 시간만 다시 채운다
		HitSlowTimeLeft = GameTuning::ZombieHitSlowTime;
		PlayZombieHitShake();
		if (Info.bZombieMelee) WeaponFeel->OnZombieMeleeHit();
		EscapeNetwork::EmitEffect(*this, Info.bZombieMelee ? EEscapeEffect::ZombieMeleeHit : EEscapeEffect::ZombieHit);
	}
}

void ASurvivorCharacter::PlayZombieHitShake()
{
	APlayerController* PC = GetController();
	APlayerCameraManager* CameraManager = PC ? PC->GetCameraManager() : nullptr;
	if (!CameraManager) return;

	// 짧고 약하게: 0.25초, 회전 1도 미만. 기본 Shake 클래스의 설정은 다른 곳(엔진 F6 테스트)이 바꿀 수 있어 전부 덮어쓴다
	UCameraShakeBase* Shake = CameraManager->StartCameraShake(UCameraShakeBase::StaticClass(), 1.0f);
	if (!Shake) return;
	Shake->Duration = 0.25f;
	Shake->BlendInTime = 0.0f;
	Shake->BlendOutTime = 0.15f;
	Shake->LocationX = {};
	Shake->LocationY = {};
	Shake->LocationZ = {};
	Shake->RotationPitch = { 0.6f, 18.0f, EInitialWaveOscillatorOffsetType::Zero };
	Shake->RotationYaw = { 0.4f, 22.0f, EInitialWaveOscillatorOffsetType::Random };
	Shake->RotationRoll = { 0.5f, 15.0f, EInitialWaveOscillatorOffsetType::Random };
	Shake->FOV = {};
	Shake->StartShake(1.0f);
}

void ASurvivorCharacter::HandleCurrentSlotChanged(ESlot Slot)
{
	Weapon->CancelReload();
	Weapon->CancelMeleeAttack();
	Weapon->SetAiming(false);
	Weapon->SetTrigger(false);   // 연사 중 전환 시 다음 무기가 바로 발사되지 않게

	// 빈사 임시 권총을 쓰는 중이면 권총 메시 유지
	if (GetLifeState() == ELifeState::Downed)
	{
		const FInventorySlot& Secondary = Inventory->GetSlot(ESlot::Secondary);
		if (Secondary.IsEmpty() || GetItemDef(Secondary.Id).IsMelee())
		{
			UpdateWeaponAugments(EItemId::Pistol);
			ApplyHeldItem(EItemId::Pistol);
			return;
		}
	}
	const EItemId Equipped = Inventory->GetSlot(Slot).Id;
	UpdateWeaponAugments(Equipped);
	ApplyHeldItem(Equipped);
}

void ASurvivorCharacter::ApplyHeldItem(EItemId Id)
{
	PresentedItem = Id;
	ApplyWeaponMesh(WeaponMesh, GetItemDef(Id));
	WeaponFeel->SetHeldItem(Id);
}

void ASurvivorCharacter::ClientShowAmmoPickup_Implementation()
{
	const APlayerController* PC = GetController();
	if (PC && PC->IsLocalController())
		if (auto* HUD = Cast<AEscapeHUD>(PC->GetHUD())) HUD->PlayAmmoPickup();
}

void ASurvivorCharacter::CaptureNetworkState(FEscapeSurvivorState& State)
{
	for (int32 Index = 0; Index < static_cast<int32>(ESlot::Count); ++Index)
		State.Slots[Index] = Inventory->GetSlot(static_cast<ESlot>(Index));

	State.CurrentSlot = Inventory->GetCurrentSlot();
	if (const FInventorySlot* Pistol = Weapon->GetDownedPistol()) State.DownedPistol = *Pistol;
	State.Life = Health->GetState();
	State.Health = Health->GetHealth();
	State.MaxHealth = Health->GetMaxHealth();
	State.TempHealth = Health->GetTempHealth();
	State.DownedHealth = Health->GetDownedHealth();
	State.RespawnTime = RespawnTimeLeft;
	State.ReloadProgress = Weapon->IsReloading() ? Weapon->GetReloadProgress() : -1.0f;
	State.ReloadDuration = Weapon->GetReloadDuration();
	State.ReloadSequence = Weapon->GetReloadSequence();
	State.ShotgunReloadShellCount = static_cast<uint8>(Weapon->GetShotgunReloadShellCount());
	State.InteractionProgress = Interaction->IsBusy() ? Interaction->GetProgress() : -1.0f;
	if (Interaction->IsBusy()) State.InteractionText = Interaction->GetText();
	State.InteractionIcon = static_cast<uint8>(Interaction->GetIcon());
	State.Spread = Weapon->GetCurrentSpreadDeg();
	State.HitAge = Weapon->GetLastHitAge();
	if (State.HitAge < 2.0f) State.HitText = Weapon->GetLastHitText();
	const FVector Velocity = GetVelocity();
	State.MoveSpeed = FVector(Velocity.X, Velocity.Y, 0.0f).Size();
	if (GetController()) State.AimPitch = -GetController()->ControlRotation.Pitch;

	if (bCrouching) State.Flags |= FEscapeSurvivorState::Crouching;
	if (Weapon->IsAiming()) State.Flags |= FEscapeSurvivorState::Aiming;
	if (Inventory->IsSwitching()) State.Flags |= FEscapeSurvivorState::Switching;
	if (AZombieActor::bDebugFreezeAI) State.Flags |= FEscapeSurvivorState::ZombieFrozen;
	if (GetSkeletalMeshComponent()->IsRagdollActive()) State.Flags |= FEscapeSurvivorState::Ragdoll;
	if (IsFalling()) State.Flags |= FEscapeSurvivorState::Falling;
	if (Health->IsBeingRevived()) State.Flags |= FEscapeSurvivorState::BeingRevived;
	if (bFlashlightOn) State.Flags |= FEscapeSurvivorState::FlashlightOn;
	if (GetController() && !GetController()->IsLocalController())
	{
		if (const AInteractableActor* Target = FindAvailableInteractable())
			State.AimInteractableId = Target->GetNetActorId();
	}
}

void ASurvivorCharacter::ApplyNetworkState(const FEscapeSurvivorState& State)
{
	const bool bWasDead = IsSurvivorDead();
	Inventory->ApplyPresentation(State.Slots, State.CurrentSlot, (State.Flags & FEscapeSurvivorState::Switching) != 0);
	Health->ApplyPresentation(State.Life, State.Health, State.MaxHealth, State.TempHealth, State.DownedHealth,
		(State.Flags & FEscapeSurvivorState::BeingRevived) != 0);
	Weapon->ApplyPresentation(State.DownedPistol, (State.Flags & FEscapeSurvivorState::Aiming) != 0,
		State.ReloadProgress, State.ReloadDuration, State.ReloadSequence,
		State.ShotgunReloadShellCount, State.Spread, State.HitAge, State.HitText);
	const bool bFalling = (State.Flags & FEscapeSurvivorState::Falling) != 0;
	WeaponFeel->SetReplicatedMovement(State.MoveSpeed, bFalling);
	Interaction->ApplyPresentation(State.InteractionProgress, State.InteractionText, static_cast<EInteractionIcon>(State.InteractionIcon));
	if (State.Life == ELifeState::Alive)
		SetCrouchTarget((State.Flags & FEscapeSurvivorState::Crouching) != 0);
	else
		ResetCrouch();
	bFlashlightOn = (State.Flags & FEscapeSurvivorState::FlashlightOn) != 0;
	NetworkFlashlightMoveSpeed = State.MoveSpeed;
	NetworkFlashlightPitch = -State.AimPitch;
	RespawnTimeLeft = State.RespawnTime;
	NetworkAimInteractableId = State.AimInteractableId;
	AZombieActor::bDebugFreezeAI = (State.Flags & FEscapeSurvivorState::ZombieFrozen) != 0;
	if (!(State.Flags & FEscapeSurvivorState::Ragdoll)) GetSkeletalMeshComponent()->ClearReplicatedRagdollPose();
	if (bWasDead != IsSurvivorDead())
	{
		if (IsSurvivorDead()) DeathOrbitRotation = DeathOrbitStartRotation;
		UpdateLocalPresentation(GetController() && GetController()->IsLocalController());
	}

	const EItemId Held = !State.DownedPistol.IsEmpty() ? State.DownedPistol.Id : Inventory->GetCurrent().Id;
	if (Held != PresentedItem) ApplyHeldItem(Held);
	if (auto* Anim = Cast<UAnimGraphInstance>(GetSkeletalMeshComponent()->GetAnimInstance()))
	{
		Anim->SetFloat("Speed", State.MoveSpeed);
		Anim->SetFloat("SurvivorAimPitch", State.AimPitch);
		Anim->SetFloat("WeaponPose", GetWeaponPoseValue(State.Life, Held));
		Anim->SetBool("bCrouch", bCrouching);
		Anim->SetBool("bFalling", bFalling);
		Anim->SetBool("bDowned", State.Life == ELifeState::Downed);
		Anim->SetBool("bDead", State.Life == ELifeState::Dead && !bFalling);
	}
}

// ---------------- 맵 이동 ----------------

FSurvivorTravelState ASurvivorCharacter::MakeTravelState() const
{
	FSurvivorTravelState State;
	State.bValid = true;
	State.CharacterIndex = SurvivorCharacterIndex;
	State.Augments = OwnedAugments;
	State.GenjiStacks = GenjiStacks;

	// 죽은 생존자는 증강을 유지하고 기본 체력과 권총으로 다시 시작한다.
	State.bWasDead = GetLifeState() == ELifeState::Dead;
	if (State.bWasDead) return State;

	if (GetLifeState() == ELifeState::Downed)
	{
		// 빈사로 도착했으면 일으켜 준 것과 같은 체력으로 시작한다
		State.Health = GameTuning::ReviveHealth;
		State.TempHealth = GameTuning::ReviveTempHealth;
	}
	else
	{
		State.Health = Health->GetHealth();
		State.TempHealth = Health->GetTempHealth();
	}
	for (int32 Index = 0; Index < static_cast<int32>(ESlot::Count); ++Index)
		State.Slots[Index] = Inventory->GetSlot(static_cast<ESlot>(Index));
	State.CurrentSlot = Inventory->GetCurrentSlot();
	State.LastSlot = Inventory->GetLastSlot();
	State.bFlashlightOn = bFlashlightOn;
	State.HealingFactorElapsed = HealingFactorElapsed;
	State.AmmoSupplyElapsed = AmmoSupplyElapsed;
	State.AdrenalineTimeLeft = Stats->GetModifierTimeLeft(EStatSource::Adrenaline, EStat::MoveSpeed);
	return State;
}

void ASurvivorCharacter::RestoreTravelState(const FSurvivorTravelState& State)
{
	if (!State.bValid || !GetWorld() || !GetWorld()->HasAuthority()) return;
	// 최대 체력을 먼저 계산한다. 증강 획득 시의 회복이나 보급 무기 지급은 한 번만 일어난다.
	GenjiStacks = State.GenjiStacks;
	OwnedAugments = State.Augments;
	for (EEscapeAugment Augment : OwnedAugments) ApplyAugment(Augment);
	++AugmentRevision;
	RestoredAugmentSyncDelay = 1.0f;

	if (State.bWasDead) Health->ResetForRespawn();
	else Health->RestoreForTravel(State.Health, State.TempHealth);

	bFlashlightOn = State.bFlashlightOn;
	HealingFactorElapsed = State.HealingFactorElapsed;
	AmmoSupplyElapsed = State.AmmoSupplyElapsed;
	if (State.AdrenalineTimeLeft > 0.0f) ApplyAdrenaline(State.AdrenalineTimeLeft);

	FInventorySlot Slots[static_cast<int32>(ESlot::Count)];
	std::copy_n(State.Slots, static_cast<int32>(ESlot::Count), Slots);
	if (Slots[static_cast<int32>(ESlot::Secondary)].IsEmpty())
		Slots[static_cast<int32>(ESlot::Secondary)] = MakeFullSlot(EItemId::Pistol);
	Inventory->RestoreSlots(Slots, State.CurrentSlot, State.LastSlot);
}

// ---------------- 회복 아이템 ----------------

namespace
{
	// 키트: 체력이 가득이면 효과 없음. 진통제: 체력 + 임시 체력이 가득이면 효과 없음.
	// 아드레날린은 이동 속도 버프가 있으니 언제든 쓸 수 있다.
	bool CanBenefitFromHeal(const USurvivorHealthComponent* HealthComp, EItemKind Kind)
	{
		if (!HealthComp) return false;
		const float Max = HealthComp->GetMaxHealth();
		switch (Kind)
		{
		case EItemKind::Medkit: return HealthComp->GetHealth() < Max;
		case EItemKind::Pills:  return HealthComp->GetHealth() + HealthComp->GetTempHealth() < Max;
		default:                return true;
		}
	}
}

void ASurvivorCharacter::ApplyAdrenaline(float Duration)
{
	Stats->AddModifier(EStatSource::Adrenaline, EStat::MoveSpeed, GameTuning::AdrenalineMoveBonus, Duration);
	Stats->AddModifier(EStatSource::Adrenaline, EStat::InteractSpeed, GameTuning::AdrenalineInteractBonus, Duration);
}

void ASurvivorCharacter::UseHealItemOnSelf()
{
	const FItemDef& Def = GetItemDef(Inventory->GetCurrent().Id);
	if (!Def.IsHealItem()) return;
	if (!CanBenefitFromHeal(Health, Def.Kind)) return;   // 효과가 없으면 쓰지 않는다 (아이템 보존)

	// 진통제·아드레날린은 UseTime 0 → Begin 안에서 즉시 완료된다
	FInteraction Info;
	Info.Text = "치료 중";
	Info.Icon = EInteractionIcon::Medical;
	Info.Duration = Def.UseTime;
	Info.bCancelOnZombieHit = true;
	const bool bTimedHeal = Def.UseTime > 0.0f;
	if (!bTimedHeal) PlayAnimMontage(SurvivorMontage::UseItem);
	else Info.OnCancel = [this]() { StopHealMontage(); };
	const EItemId ItemId = Def.Id;
	const EItemKind Kind = Def.Kind;
	const float HealAmount = Def.Heal;
	const float TempHealAmount = Def.TempHeal;
	Info.OnComplete = [this, ItemId, Kind, HealAmount, TempHealAmount]()
	{
		if (GetLifeState() != ELifeState::Alive) return;
		switch (Kind)
		{
		case EItemKind::Medkit:
			Health->Heal(HealAmount);
			break;
		case EItemKind::Pills:
			Health->AddTempHealth(TempHealAmount);
			if (WeaponFeel) WeaponFeel->OnItemUsed(ItemId);
			break;
		case EItemKind::Adrenaline:
			Health->AddTempHealth(TempHealAmount);
			// 같은 출처로 다시 넣으면 교체 → 중첩 없이 30초 재시작
			ApplyAdrenaline(GameTuning::AdrenalineDuration);
			if (WeaponFeel) WeaponFeel->OnItemUsed(ItemId);
			break;
		default:
			return;
		}
		Inventory->ConsumeCurrent();
	};
	Interaction->Begin(Info, KeyLButton);
	if (bTimedHeal && Interaction->IsBusy()) PlayHealMontage(SurvivorMontage::HealSelf);
}

bool ASurvivorCharacter::UseHealItemOnTarget(ASurvivorCharacter* Target)
{
	if (!Target || Target == this) return false;
	if (Target->GetLifeState() != ELifeState::Alive) return false;   // 빈사 동료에게는 일으키기만

	const FInventorySlot Item = Inventory->GetCurrent();
	const FItemDef& Def = GetItemDef(Item.Id);
	if (!Def.IsHealItem()) return false;

	if (Def.Kind == EItemKind::Medkit)
	{
		if (!CanBenefitFromHeal(Target->GetHealth(), Def.Kind)) return false;
		FInteraction Info;
		Info.Target = Target;
		Info.Text = "동료 치료 중";
		Info.Icon = EInteractionIcon::Medical;   // EscapeHUD가 이 문구로 치료받는 쪽을 찾는다
		Info.Duration = Def.UseTime;
		Info.bCancelOnZombieHit = true;
		Info.OnCancel = [this]() { StopHealMontage(); };
		const float HealAmount = Def.Heal;
		Info.OnComplete = [this, Target, HealAmount]()
		{
			if (GetLifeState() != ELifeState::Alive) return;
			if (Target->GetLifeState() == ELifeState::Alive)
				Target->GetHealth()->Heal(HealAmount);
			// TODO 그사이 동료가 빈사·사망하면 키트를 쓰지 않고 끝낼지 결정 (지금은 회복 없이 소모)
			Inventory->ConsumeCurrent();
		};
		Interaction->Begin(Info, KeyRButton);
		if (Interaction->IsBusy()) PlayHealMontage(SurvivorMontage::HealFriend);
		return true;
	}

	// 진통제·아드레날린: 동료의 보조 회복 슬롯이 비었을 때만 건네준다
	UInventoryComponent* TargetInventory = Target->GetInventory();
	if (!TargetInventory || !TargetInventory->GetSlot(ESlot::SubHeal).IsEmpty()) return false;
	TargetInventory->Give(Item, false);
	Inventory->ConsumeCurrent();
	return true;
}

void ASurvivorCharacter::PlayHealMontage(const char* MontagePath)
{
	// 클립 길이(자신 5.6초, 동료 7초)를 실제 치료 시간(아드레날린이면 절반)에 맞춘다
	const float ClipLength = PlayAnimMontage(MontagePath);
	const float Required = Interaction->GetRequiredTime();
	if (ClipLength > 0.0f && Required > 0.0f)
		PlayAnimMontage(MontagePath, ClipLength / Required);
}

void ASurvivorCharacter::StopHealMontage()
{
	if (auto* Anim = Cast<UAnimGraphInstance>(GetSkeletalMeshComponent() ? GetSkeletalMeshComponent()->GetAnimInstance() : nullptr))
		Anim->StopMontage("UpperBody");
}

// ---------------- 매 프레임 ----------------

float ASurvivorCharacter::UpdateFirstPersonFocus(float DeltaTime, const FMinimalViewInfo& POV, const FVector& Forward)
{
	constexpr float MaxFocusDistance = 20.0f;
	constexpr float FocusSpeed = 8.0f;
	float TargetDistance = MaxFocusDistance;
	if (UWorld* World = GetWorld())
	{
		const FRay Ray{ POV.Location, Forward };
		const FCollisionQueryParams Params(this);
		// 월드 지형과 캐릭터 캡슐을 모두 검사해 조준점에서 가장 가까운 표면을 찾는다.
		for (ECollisionChannel Channel : { ECollisionChannel::Visibility, ECollisionChannel::Pawn })
		{
			FHitResult Hit;
			if (World->RaycastSingle(Ray, Hit, TargetDistance, Channel, Params))
				TargetDistance = std::max(Hit.Distance, POV.NearClip);
		}
	}

	if (FirstPersonFocusDistance <= 0.0f)
		FirstPersonFocusDistance = TargetDistance;
	else
		FirstPersonFocusDistance = FMath::Lerp(FirstPersonFocusDistance, TargetDistance, 1.0f - std::exp(-FocusSpeed * DeltaTime));
	return FirstPersonFocusDistance;
}

void ASurvivorCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutPOV)
{
	Super::CalcCamera(DeltaTime, OutPOV);

	const APlayerController* PC = GetController();
	const bool bDead = IsSurvivorDead();
	if (PC && PC->IsLocalController() && (bDead || bPinnedView))
	{
		// 사망: 캡슐이 멈춘 뒤에도 래그돌의 골반 본을 따라간다.
		// 붙잡힘: 메시가 좀비 쪽으로 옮겨지므로 캡슐보다 골반 본이 실제 몸 위치다.
		FVector Focus = GetActorLocation() + FVector(0.0f, 0.0f, DownedEyeHeight);
		if (const USkeletalMeshComponent* Mesh = GetSkeletalMeshComponent())
		{
			const int32 Pelvis = Mesh->FindBoneIndex("ValveBiped.Bip01_Pelvis");
			if (Pelvis >= 0)
				Focus = Mesh->GetBoneWorldMatrix(Pelvis).TransformPosition(FVector::ZeroVector) + FVector(0.0f, 0.0f, 0.15f);
		}

		OutPOV.Rotation = DeathOrbitRotation;
		if (bDead) OutPOV.Rotation.Yaw += GetActorRotation().Yaw;   // 붙잡힘 Orbit은 월드 Yaw
		const FVector ToCamera = -OutPOV.Rotation.Quaternion().GetForwardVector();
		OutPOV.Location = Focus + ToCamera * DeathOrbitDistance;
		if (UWorld* World = GetWorld())
		{
			// 좀비의 캡슐과 래그돌은 건너뛰고, 벽과 바닥은 카메라를 막는다.
			FCollisionQueryParams Params(this);
			Params.IgnoredActorClass = AZombieActor::StaticClass();
			FHitResult Hit;
			if (World->SweepSingle(FRay(Focus, ToCamera), DeathOrbitDistance, DeathOrbitProbeRadius, Hit,
				ECollisionChannel::Camera, Params))
				OutPOV.Location = Hit.Location;
		}
		FirstPersonFocusDistance = 0.0f;
		return;
	}

	FDepthOfFieldSettings& DOF = OutPOV.DepthOfField;
	if (!PC || !PC->IsLocalController() || !ShouldShowHealthEffects() || DOF.bEnabled)
	{
		FirstPersonFocusDistance = 0.0f;
		return;
	}

	const FVector Forward = OutPOV.Rotation.Quaternion().GetForwardVector();
	const bool bThirdPerson = DebugViewMode != 0 || bPinnedView;
	if (bThirdPerson)
	{
		const FVector Chest = GetActorLocation() + FVector(0.0f, 0.0f, GetEyeHeight() + DebugOrbitFocusZOffset);
		DOF.FocalDistance = std::max(Forward.Dot(Chest - OutPOV.Location), OutPOV.NearClip);
		FirstPersonFocusDistance = 0.0f;
	}
	else
	{
		DOF.FocalDistance = UpdateFirstPersonFocus(DeltaTime, OutPOV, Forward);
	}

	DOF.bEnabled = true;
	DOF.FocusRange = 0.85f;
	DOF.FocusFalloffDistance = 5.0f;
	DOF.NearMaxBlurRadius = bThirdPerson ? 3.0f : 0.0f; // 1인칭 손과 무기는 선명하게 유지한다.
	DOF.FarMaxBlurRadius = 4.0f;
}

void ASurvivorCharacter::UpdateMovementSpeed()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (!Movement) return;
	// 점프 높이도 GameTuning.lua에서 바뀔 수 있어 매 프레임 맞춘다
	Movement->JumpZVelocity = std::sqrt(2.0f * Gravity * GameTuning::JumpHeight) * WorldToCm;
	if (GetWorld() && !GetWorld()->HasAuthority())
	{
		Movement->MaxWalkSpeed = ReplicatedMaxWalkSpeed;
		return;
	}

	if (GetLifeState() != ELifeState::Alive || Interaction->IsBusy())
	{
		Movement->MaxWalkSpeed = 0.0f;
		ReplicatedMaxWalkSpeed = 0.0f;
		return;
	}

	float Speed = bCrouching ? BaseCrouchMoveSpeed : BaseMoveSpeed;
	Speed *= Stats->Get(EStat::MoveSpeed);
	if (HasAugment(EEscapeAugment::FleetFoot)) Speed *= 2.0f;   // 빠른발: 이동 속도 2배
	if (IsLowHealth())
		Speed *= GameTuning::LowHealthSpeedScale;
	if (HitSlowTimeLeft > 0.0f)
		Speed *= GameTuning::ZombieHitSlowScale;
	Movement->MaxWalkSpeed = Speed * WorldToCm; // m/s → cm/s (이동 컴포넌트는 cm/s)
	ReplicatedMaxWalkSpeed = Movement->MaxWalkSpeed;
}

void ASurvivorCharacter::UpdateAnimationVariables(float DeltaTime)
{
	USkeletalMeshComponent* MeshComponent = GetSkeletalMeshComponent();
	UAnimGraphInstance* AnimGraph = MeshComponent ? Cast<UAnimGraphInstance>(MeshComponent->GetAnimInstance()) : nullptr;
	if (!AnimGraph) return;

	const FVector Velocity = GetVelocity();
	const FVector Horizontal(Velocity.X, Velocity.Y, 0.0f);
	float Direction = 0.0f;
	if (Horizontal.SizeSquared() > SMALL_NUMBER)
	{
		const FQuat Facing = GetActorQuat();
		Direction = FMath::RadiansToDegrees(std::atan2(Horizontal.Dot(Facing.GetRightVector()), Horizontal.Dot(Facing.GetForwardVector())));
	}

	float AimPitch = 0.0f;
	if (const APlayerController* PC = GetController())
		AimPitch = std::clamp(-PC->ControlRotation.Pitch, -90.0f, 90.0f);   // 엔진 AimPitch와 같은 부호 (위 = +)

	const ELifeState State = GetLifeState();
	const float WeaponPose = GetWeaponPoseValue(State, Inventory->GetCurrent().Id);

	AnimGraph->SetFloat("Speed", Horizontal.Size());   // m/s
	AnimGraph->SetFloat("Direction", Direction);
	AnimGraph->SetBool("bCrouch", bCrouching);
	const bool bFalling = IsFalling();
	AnimGraph->SetBool("bFalling", bFalling);
	AnimGraph->SetBool("bDowned", State == ELifeState::Downed);
	// 사망 처리는 즉시 진행하고, 사망 애니메이션은 착지한 뒤 시작한다.
	AnimGraph->SetBool("bDead", State == ELifeState::Dead && !bFalling);
	AnimGraph->SetFloat("SurvivorAimPitch", AimPitch);   // "AimPitch"는 엔진이 매 프레임 덮어쓴다
	AnimGraph->SetFloat("WeaponPose", WeaponPose);
}
