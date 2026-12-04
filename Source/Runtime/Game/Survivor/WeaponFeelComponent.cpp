#include "EnginePCH.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/ItemTable.h"
#include "Asset/AssetManager.h"
#include "Audio/SoundWave.h"
#include "Camera/CameraComponent.h"
#include "Components/ParticleSystemComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameplayStatics.h"
#include "Engine/World.h"
#include "Game/EscapeNetwork.h"
#include "GameFramework/PlayerController.h"
#include "Math/RandomStream.h"
#include "Particles/ParticleSystem.h"
#include <cmath>

namespace
{
	// 경로는 ZombieEscape/Content 기준
	const char* const GunMetal = "Materials/Weapon/GunMetal.material";
	const char* const MeleeBlade = "Materials/Weapon/MeleeBlade.material";
	const char* const HealItem = "Materials/Weapon/HealItem.material";
	const char* const MuzzleParticle = "Particles/MuzzleFlash.particle";
	const char* const SparkParticle = "Particles/HitParticles.particle";
	const char* const BloodParticle = "Particles/BloodSplatter.particle";
	const char* const GunSound = "Sounds/GunFire.wav";   // TODO 총마다 소리 애셋이 오면 FGunFeel에 경로를 둔다

	constexpr int32 ImpactPoolSize = 8;

	// 카메라 기준 뷰모델 위치 (m): 오른쪽 아래. 무기 뒤끝이 카메라 앞 ViewModelNear에 온다
	constexpr float ViewModelNear = 0.42f;
	constexpr float ViewModelRight = 0.2f;
	constexpr float ViewModelDown = -0.2f;
	constexpr float ViewModelMeshShortNear = 0.34f;   // 권총·SMG 실제 메시 앞 거리
	constexpr float ViewModelMeshLongNear = 0.20f;    // 소총·샷건·저격 실제 메시 앞 거리 (몸 쪽으로 당김)
	constexpr float ViewModelMeshRight = 0.18f;
	constexpr float ViewModelMeshDown = -0.18f;
	constexpr float KickRecoverSpeed = 14.0f;   // 뷰모델 반동이 돌아오는 속도 (1/s)
	constexpr float SwingDuration = 0.25f;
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
		float SoundPitch = 1.0f;
		float SoundVolume = 1.0f;
	};

	FGunFeel GetGunFeel(EItemId Id)
	{
		switch (Id)
		{
		case EItemId::Pistol:       return { 1.2f, 0.04f, 1.35f, 0.7f };
		case EItemId::SMG:          return { 0.45f, 0.025f, 1.2f, 0.6f };
		case EItemId::AssaultRifle: return { 0.7f, 0.035f, 1.0f, 0.8f };
		case EItemId::Shotgun:      return { 4.0f, 0.10f, 0.7f, 1.0f };
		case EItemId::Sniper:       return { 5.0f, 0.12f, 0.6f, 1.0f };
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
	ViewModel = Cast<UStaticMeshComponent>(Survivor->AddComponent(UStaticMeshComponent::StaticClass(), FName("ViewModel")));
	if (ViewModel)
	{
		ViewModel->SetupAttachment(Camera, EAttachmentRule::KeepRelative);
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

void UWeaponFeelComponent::SetHeldItem(EItemId Id)
{
	HeldItem = Id;
	bViewModelHasMesh = false;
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
			ViewModel->SetVisibility(bFirstPerson);
			KickBack = 0.0f;
			KickPitch = 0.0f;
			SwingTime = 0.0f;
			UpdateViewModelTransform();
			return;
		}
	}

	const FWeaponPlaceholderShape& Shape = GetWeaponPlaceholderShape(Id);
	if (Shape.Size.X <= 0.0f)
	{
		ViewModel->SetVisibility(false);
		return;
	}
	ViewModel->SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Cube"));
	if (Shape.MaterialPath[0] != '\0')
	{
		if (UMaterialInterface* Material = UAssetManager::LoadMaterialAsset(Shape.MaterialPath))
			ViewModel->SetMaterial(0, Material);
	}
	ViewModel->SetRelativeScale3D(Shape.Size);
	ViewModel->SetVisibility(bFirstPerson);
	KickBack = 0.0f;
	KickPitch = 0.0f;
	SwingTime = 0.0f;
	UpdateViewModelTransform();
}

void UWeaponFeelComponent::SetFirstPersonVisible(bool bVisible)
{
	if (bFirstPerson == bVisible) return;
	bFirstPerson = bVisible;
	if (ViewModel) ViewModel->SetVisibility(bVisible && GetWeaponPlaceholderShape(HeldItem).Size.X > 0.0f);
}

void UWeaponFeelComponent::UpdateViewModelTransform()
{
	if (!ViewModel) return;
	const FWeaponPlaceholderShape& Shape = GetWeaponPlaceholderShape(HeldItem);

	// 휘두르기: 0.25초 동안 오른쪽 위에서 왼쪽 아래로 쓸어내린다
	float SwingYaw = 0.0f;
	float SwingPitch = 0.0f;
	if (SwingTime > 0.0f)
	{
		const float T = 1.0f - SwingTime / SwingDuration;   // 0 → 1
		SwingYaw = 40.0f - 80.0f * T;
		SwingPitch = -60.0f * std::sin(T * PI);
	}

	if (bViewModelHasMesh)
	{
		// 실제 무기 메시: 긴 총기(소총·샷건·저격)는 몸 쪽으로 더 당겨 배치한다
		const bool bLongGun = (HeldItem == EItemId::AssaultRifle || HeldItem == EItemId::Shotgun || HeldItem == EItemId::Sniper);
		const float Near = bLongGun ? ViewModelMeshLongNear : ViewModelMeshShortNear;
		ViewModel->SetRelativeLocation(FVector(Near - KickBack, ViewModelMeshRight, ViewModelMeshDown));
		ViewModel->SetRelativeRotation(FRotator(KickPitch + SwingPitch, SwingYaw, 0.0f));
		return;
	}

	const float HalfLength = Shape.Size.X * 0.5f;
	ViewModel->SetRelativeLocation(FVector(ViewModelNear + HalfLength - KickBack, ViewModelRight, ViewModelDown));
	ViewModel->SetRelativeRotation(FRotator(Shape.PitchDeg + KickPitch + SwingPitch, SwingYaw, 0.0f));
}

void UWeaponFeelComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	const float Recover = std::exp(-KickRecoverSpeed * DeltaTime);
	KickBack *= Recover;
	KickPitch *= Recover;
	SwingTime = FMath::Max(0.0f, SwingTime - DeltaTime);
	TimeSinceShot += DeltaTime;

	if (RecoilDebt > 0.0f && TimeSinceShot >= RecoilRecoverDelay)
	{
		const float Step = FMath::Min(RecoilDebt, RecoilRecoverSpeed * DeltaTime);
		RecoilDebt -= Step;
		ASurvivorCharacter* Owner = GetSurvivor();
		if (APlayerController* PC = Owner ? Owner->GetController() : nullptr)
			PC->ControlRotation.Pitch = FMath::Clamp(PC->ControlRotation.Pitch + Step, -89.9f, 89.9f);
	}

	// 저격 정조준 중에는 뷰모델을 숨긴다 (화면 가림)
	if (ViewModel && bFirstPerson)
	{
		ASurvivorCharacter* Survivor = GetSurvivor();
		const bool bAiming = Survivor && Survivor->GetWeapon() && Survivor->GetWeapon()->IsAiming();
		const bool bShow = !bAiming && GetWeaponPlaceholderShape(HeldItem).Size.X > 0.0f;
		ViewModel->SetVisibility(bShow);
	}
	UpdateViewModelTransform();
}

void UWeaponFeelComponent::TickClientPresentation(float DeltaTime)
{
	TickComponent(DeltaTime);
	if (Muzzle) Muzzle->TickComponent(DeltaTime);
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
	KickBack = Feel.ViewKickBack;
	KickPitch = -Feel.CameraKickDeg * 2.0f;   // 뷰모델 총구가 들린다

	// 총구 화염: 뷰모델 앞끝
	if (Muzzle)
	{
		const float Length = GetWeaponPlaceholderShape(Def.Id).Size.X;
		if (bFirstPerson)
		{
			Muzzle->SetupAttachment(Survivor->GetCamera(), EAttachmentRule::KeepRelative);
			Muzzle->SetRelativeLocation(FVector(ViewModelNear + Length + 0.03f, ViewModelRight, ViewModelDown + 0.03f));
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

	if (USoundWave* Sound = UAssetManager::Get().LoadSound(GunSound))
	{
		if (Survivor->GetController() && Survivor->GetController()->IsLocalController())
			UGameplayStatics::PlaySound2D(World, Sound, Feel.SoundVolume, Feel.SoundPitch);
		else
			UGameplayStatics::PlaySoundAtLocation(World, Sound, Survivor->GetActorLocation(), Feel.SoundVolume, Feel.SoundPitch);
	}
}

void UWeaponFeelComponent::OnBulletImpact(const FVector& Location, bool bFlesh)
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, bFlesh ? EEscapeEffect::FleshImpact : EEscapeEffect::Impact,
			EItemId::None, Location);
	if (bFlesh) PlayPooled(BloodPool, NextBlood, Location);
	else PlayPooled(SparkPool, NextSpark, Location);
}

void UWeaponFeelComponent::OnMeleeSwing()
{
	if (ASurvivorCharacter* Survivor = GetSurvivor())
		EscapeNetwork::EmitEffect(*Survivor, EEscapeEffect::Melee);
	SwingTime = SwingDuration;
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
