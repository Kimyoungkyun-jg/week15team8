#include "EnginePCH.h"
#include "Game/Survivor/WeaponComponent.h"
#include "Game/Survivor/SurvivorCharacter.h"
#include "Game/Survivor/HealthComponent.h"
#include "Game/Survivor/InventoryComponent.h"
#include "Game/Survivor/StatComponent.h"
#include "Game/Survivor/SurvivorHealthComponent.h"
#include "Game/Survivor/WeaponFeelComponent.h"
#include "Game/ItemTable.h"
#include "Game/EscapeGameMode.h"
#include "Game/ShotgunReloadTiming.h"
#include "GameFramework/Actor/ZombieActor.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Collision/HitResult.h"
#include "Collision/Ray.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include <format>
#include "Math/RandomStream.h"
#include <cmath>
#include <algorithm>
#include <limits>

namespace
{
	constexpr float GunTraceDistance = 200.0f;   // m. 거리 감소가 없으므로 충분히 길게
	constexpr float AimFovScale = 0.35f;         // 정조준 시 FOV 배율 (테스트 후 조정)
	constexpr float ReplicatedSpreadInterpSpeed = 18.0f;

	FRandomStream& GetWeaponRandom()
	{
		static FRandomStream Stream(20261204);
		return Stream;
	}

	// Dir을 축으로 하는 반각 HalfAngleDeg 원뿔 안의 무작위 방향 (원뿔 면적에 고르게)
	FVector RandomDirectionInCone(const FVector& Dir, float HalfAngleDeg)
	{
		const FVector Forward = Dir.GetSafeNormal();
		if (HalfAngleDeg <= 0.0f || Forward.SizeSquared() <= SMALL_NUMBER) return Forward;

		FRandomStream& Random = GetWeaponRandom();
		const float CosHalf = std::cos(FMath::DegreesToRadians(HalfAngleDeg));
		const float CosTheta = Random.FRandRange(CosHalf, 1.0f);
		const float SinTheta = std::sqrt(FMath::Max(0.0f, 1.0f - CosTheta * CosTheta));
		const float Phi = Random.FRandRange(0.0f, 2.0f * PI);

		// Forward에 수직인 두 축
		const FVector Helper = std::fabs(Forward.Z) < 0.99f ? FVector(0.0f, 0.0f, 1.0f) : FVector(1.0f, 0.0f, 0.0f);
		const FVector Right = Forward.Cross(Helper).GetSafeNormal();
		const FVector Up = Right.Cross(Forward).GetSafeNormal();

		return (Forward * CosTheta + Right * (SinTheta * std::cos(Phi)) + Up * (SinTheta * std::sin(Phi))).GetSafeNormal();
	}

	// 수평 전방 부채꼴(전체 각도 ArcDeg, 반경 Range) 안의 액터인지
	bool IsInFrontArc(const FVector& Origin, const FVector& Forward2D, const AActor* Target, float Range, float ArcDeg)
	{
		FVector ToTarget = Target->GetActorLocation() - Origin;
		ToTarget.Z = 0.0f;
		const float DistSq = ToTarget.SizeSquared();
		if (DistSq > Range * Range) return false;
		if (DistSq <= SMALL_NUMBER) return true;   // 겹쳐 있으면 맞은 것으로 친다
		const float CosHalf = std::cos(FMath::DegreesToRadians(ArcDeg * 0.5f));
		return ToTarget.GetSafeNormal().Dot(Forward2D) >= CosHalf;
	}

	FVector Flatten(const FVector& V)
	{
		FVector Out = V;
		Out.Z = 0.0f;
		return Out.GetSafeNormal();
	}
}

UWeaponComponent::UWeaponComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UWeaponComponent::SetTrigger(bool bDown)
{
	const bool bPressed = bDown && !bTriggerDown;
	bTriggerDown = bDown;
	if (!bPressed) return;
	if (const FInventorySlot* Slot = GetActiveWeaponSlot(); Slot && MeleeCombo::IsComboWeapon(Slot->Id) && FireCooldown > 0.0f)
	{
		const uint8 QueueLimit = Slot->Id == EItemId::Katana ? 2 : 1;
		if (QueuedMeleeSlashes < QueueLimit) ++QueuedMeleeSlashes;
		return;
	}
	TryFireOnce();
}

void UWeaponComponent::ResetMeleeCombo()
{
	NextMeleeMove = EMeleeMove::Slash1;
	QueuedMeleeSlashes = 0;
}

void UWeaponComponent::CancelMeleeAttack()
{
	PendingMeleeHit = EItemId::None;
	ResetMeleeCombo();
}

void UWeaponComponent::SetMeleeCooldown(float Duration)
{
	const UWorld* World = GetWorld();
	FireCooldown = Duration;
	MeleeCooldownEndTime = World ? World->GetTimeSeconds() + Duration : 0.0f;
}

void UWeaponComponent::Reload()
{
	if (IsReloading()) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Slot) return;
	if (UInventoryComponent* Inventory = Survivor->GetInventory(); Inventory && Inventory->IsSwitching()) return;

	const FItemDef& Def = GetItemDef(Slot->Id);
	if (!Def.IsGun()) return;
	const int32 Needed = Survivor->GetMagazineCapacity(Slot->Id) - Slot->Clip;
	if (Needed <= 0) return;
	if (!Def.HasInfiniteReserve() && Slot->Reserve <= 0) return;
	ShotgunReloadShellCount = Slot->Id == EItemId::Shotgun ? FMath::Min(Needed, Slot->Reserve) : 0;

	const float BaseDuration = ShotgunReloadShellCount > 0 ? ShotgunReloadTiming::GetDuration(ShotgunReloadShellCount) : Def.ReloadTime;
	float Duration = BaseDuration;
	if (UStatComponent* Stats = Survivor->GetStats()) Duration = Stats->ApplyTime(EStat::ReloadSpeed, Duration);
	ShotgunShellsSeated = 0;
	ShotgunReloadTimeScale = BaseDuration > 0.0f ? Duration / BaseDuration : 1.0f;
	if (Duration <= 0.0f)
	{
		FinishReload();
		return;
	}
	ReloadDuration = Duration;
	ReloadTimeLeft = Duration;
	++ReloadSequence;
	// TODO 몽타주 Reload: UAL2에 총 클립이 없다 (SurvivorMontage 참고)
}

void UWeaponComponent::CancelReload()
{
	// 샷건은 이미 넣은 탄을 그대로 둔다 (한 발씩 들어가므로 끊어도 잃지 않는다)
	ReloadTimeLeft = 0.0f;
	ShotgunReloadShellCount = 0;
	ShotgunShellsSeated = 0;
	// 슬롯이 바뀌면 정조준도 푼다
	SetAiming(false);
}

void UWeaponComponent::TryShove()
{
	if (ShoveCooldown > 0.0f) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World || !World->GetPersistentLevel()) return;
	const FInventorySlot* Slot = GetActiveWeaponSlot();
	const EItemId Item = Slot ? Slot->Id : EItemId::None;
	const bool bAnimatedShove = MeleeCombo::SupportsMove(Item, EMeleeMove::Secondary);
	if (bAnimatedShove && FireCooldown > 0.0f) return;

	// 저리가! 증강은 쿨타임을 절반으로 줄인다
	ShoveCooldown = GameTuning::ShoveCooldown * (Survivor->HasAugment(EEscapeAugment::PushAway) ? 0.5f : 1.0f);
	if (bAnimatedShove)
	{
		CancelMeleeAttack();
		SetMeleeCooldown(MeleeCombo::SecondaryDuration);
	}
	// 재장전은 건드리지 않는다
	Survivor->PlayAnimMontage(SurvivorMontage::Shove);
	UWeaponFeelComponent* Feel = Survivor->GetWeaponFeel();
	if (Feel)
	{
		if (bAnimatedShove) Feel->OnMeleeComboMove(Item, EMeleeMove::Secondary, FireCooldown);
		else Feel->OnShove();
	}
	bool bShoveHitSounded = false;   // 여러 마리를 밀쳐도 맞는 소리는 한 번

	const FVector Origin = Survivor->GetActorLocation();
	const FVector Forward = Flatten(Survivor->GetAimDirection());
	if (Forward.SizeSquared() <= SMALL_NUMBER) return;
	// 스트롱 스트롱: 4배 멀리, 위 대각선으로 띄워 날린다
	const bool bStrongShove = Survivor->HasAugment(EEscapeAugment::StrongStrong);
	const float PushDistance = GameTuning::ShovePushDistance * (bStrongShove ? 4.0f : 1.0f);

	for (AActor* Actor : World->GetPersistentLevel()->GetActors())
	{
		if (!IsValid(Actor) || Actor == Survivor) continue;
		if (!IsInFrontArc(Origin, Forward, Actor, GameTuning::ShoveRange, GameTuning::ShoveAngleDeg)) continue;

		// TODO 보스는 밀치기 면역 (보스 클래스가 생기면 여기서 continue)
		// TODO 특수 좀비 기절 (특수 좀비 클래스가 생기면 여기서 처리)
		// TODO 헌터에게 덮쳐진 동료 구출: 대상이 생존자이고 헌터에게 붙잡혀 있으면 헌터를 떼어낸다
		if (AZombieActor* Zombie = Cast<AZombieActor>(Actor))
		{
			if (Zombie->IsDead()) continue;
			FVector PushDir = Zombie->GetActorLocation() - Origin;
			PushDir.Z = 0.0f;
			PushDir = PushDir.GetSafeNormal();
			if (PushDir.SizeSquared() <= SMALL_NUMBER) PushDir = Forward;
			Zombie->Stun(GameTuning::ShoveStunTime, PushDir * PushDistance, bStrongShove);
			if (Feel && !bShoveHitSounded)
			{
				bShoveHitSounded = true;
				Feel->OnShoveHit(Zombie->GetActorLocation());
			}
		}
	}
	if (World->HasAuthority())
		if (auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode()))
			for (const FZombieData& Snapshot : Mode->GetWaveManager().GetZombieData().GetAll())
			{
				if (!Snapshot.bAlive || Snapshot.LOD == EZombieLOD::Combat) continue;
				FVector Offset = Snapshot.Position - Origin;
				Offset.Z = 0.0f;
				if (Offset.SizeSquared() > GameTuning::ShoveRange * GameTuning::ShoveRange ||
					(Offset.SizeSquared() > SMALL_NUMBER && Offset.GetSafeNormal().Dot(Forward) <
					std::cos(FMath::DegreesToRadians(GameTuning::ShoveAngleDeg * 0.5f)))) continue;
				FZombieData* Zombie = Mode->GetWaveManager().GetZombieData().Find(Snapshot.Handle);
				if (!Zombie) continue;
				Zombie->Position += (Offset.SizeSquared() > SMALL_NUMBER ? Offset.GetSafeNormal() : Forward) * PushDistance;
				Zombie->LOD = EZombieLOD::Crowd;
				Zombie->Velocity = FVector::ZeroVector;
				Zombie->StunRemaining = GameTuning::ShoveStunTime;
				if (Feel && !bShoveHitSounded)
				{
					bShoveHitSounded = true;
					Feel->OnShoveHit(Zombie->Position);
				}
			}
}

void UWeaponComponent::SetAiming(bool bValue)
{
	if (bValue == bAiming) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	UCameraComponent* Camera = Survivor ? Survivor->GetCamera() : nullptr;

	if (bValue)
	{
		FInventorySlot* Slot = GetActiveWeaponSlot();
		if (!Slot || !GetItemDef(Slot->Id).bCanAim || !Camera) return;
		SavedFov = Camera->GetFieldOfView();
		Camera->SetFieldOfView(SavedFov * AimFovScale);
		bAiming = true;
	}
	else
	{
		// 끌 때는 무기와 상관없이 정조준 전 FOV로 되돌린다
		if (Camera && SavedFov > 0.0f) Camera->SetFieldOfView(SavedFov);
		bAiming = false;
	}
}

float UWeaponComponent::GetReloadProgress() const
{
	if (ReloadDuration <= 0.0f) return 0.0f;
	return 1.0f - ReloadTimeLeft / ReloadDuration;
}

void UWeaponComponent::SetDownedPistol(bool bEnable)
{
	if (bEnable == bUseDownedPistol) return;
	// 쓰는 무기가 바뀌므로 진행 중인 재장전·정조준은 끊는다
	CancelReload();
	CancelMeleeAttack();
	if (bEnable)
	{
		DownedPistol = MakeFullSlot(EItemId::Pistol);
		if (const ASurvivorCharacter* Survivor = GetSurvivor())
			DownedPistol.Clip = Survivor->GetMagazineCapacity(EItemId::Pistol);
	}
	else DownedPistol.Reset();
	bUseDownedPistol = bEnable;
}

void UWeaponComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	if (const UWorld* World = GetWorld(); World && MeleeCooldownEndTime > 0.0f)
	{
		// 피해와 뷰모델이 쓰는 월드 시계에 맞춰 다음 연격도 같은 프레임에 시작한다.
		FireCooldown = FMath::Max(0.0f, MeleeCooldownEndTime - World->GetTimeSeconds());
		if (FireCooldown == 0.0f) MeleeCooldownEndTime = 0.0f;
	}
	else FireCooldown = FMath::Max(0.0f, FireCooldown - DeltaTime);
	LastHitAge += DeltaTime;
	ShoveCooldown = FMath::Max(0.0f, ShoveCooldown - DeltaTime);

	if (ReloadTimeLeft > 0.0f)
	{
		ReloadTimeLeft -= DeltaTime;
		if (ShotgunReloadShellCount > 0 && !(GetWorld() && GetWorld()->IsNetClient()))
		{
			// 지금까지 지난 시간 안에 약실에 들어갔어야 할 탄을 넣는다
			using namespace ShotgunReloadTiming;
			const float Elapsed = ReloadDuration - std::max(ReloadTimeLeft, 0.0f);
			const float ClipElapsed = Elapsed / std::max(ShotgunReloadTimeScale, 0.0001f);
			const int32 Due = ClipElapsed < ShellSeatTime ? 0 : 1 + static_cast<int32>((ClipElapsed - ShellSeatTime) / LoopDuration);
			SeatShotgunShells(std::min(Due, ShotgunReloadShellCount));
		}
		if (ReloadTimeLeft <= 0.0f)
		{
			if (GetWorld() && GetWorld()->IsNetClient()) ReloadTimeLeft = 0.001f;
			else FinishReload();
		}
	}

	TickMeleeHit();
	FInventorySlot* Slot = GetActiveWeaponSlot();
	const FItemDef* Def = Slot ? &GetItemDef(Slot->Id) : nullptr;

	// 들고 있는 무기가 정조준 불가로 바뀌었으면 FOV 복구
	if (bAiming && (!Def || !Def->bCanAim)) SetAiming(false);

	if (Def && MeleeCombo::IsComboWeapon(Def->Id))
	{
		const ASurvivorCharacter* Survivor = GetSurvivor();
		if (!Survivor || !Survivor->CanAct()) ResetMeleeCombo();
		else if (FireCooldown <= 0.0f)
		{
			if (QueuedMeleeSlashes > 0)
			{
				--QueuedMeleeSlashes;
				TryFireOnce();
			}
			else if (NextMeleeMove != EMeleeMove::Slash1)
			{
				ResetMeleeCombo();
				SetMeleeCooldown(MeleeCombo::RecoveryDuration);
			}
		}
		return;
	}
	ResetMeleeCombo();
	// 자동 무기와 다른 근접무기는 누르고 있는 동안 반복한다. 존윅은 권총도 누르고 있으면 연사한다
	const ASurvivorCharacter* Shooter = GetSurvivor();
	const bool bAutoGun = Def && Def->IsGun() && (Def->bAuto ||
		(Def->Id == EItemId::Pistol && Shooter && Shooter->HasAugment(EEscapeAugment::JohnWick)));
	if (bTriggerDown && Def && FireCooldown <= 0.0f && (bAutoGun || Def->IsMelee()))
		TryFireOnce();
}

ASurvivorCharacter* UWeaponComponent::GetSurvivor() const
{
	return Cast<ASurvivorCharacter>(GetOwner());
}

FInventorySlot* UWeaponComponent::GetActiveWeaponSlot()
{
	FInventorySlot* Slot = nullptr;
	if (bUseDownedPistol)
	{
		Slot = &DownedPistol;
	}
	else
	{
		ASurvivorCharacter* Survivor = GetSurvivor();
		UInventoryComponent* Inventory = Survivor ? Survivor->GetInventory() : nullptr;
		if (!Inventory) return nullptr;
		Slot = &Inventory->GetCurrent();
	}
	if (Slot->IsEmpty()) return nullptr;
	const FItemDef& Def = GetItemDef(Slot->Id);
	// 회복 아이템은 InteractionComponent 몫
	if (!Def.IsGun() && !Def.IsMelee()) return nullptr;
	return Slot;
}

void UWeaponComponent::TryFireOnce()
{
	if (FireCooldown > 0.0f || (IsReloading() && !TryInterruptReloadToFire())) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	if (!Survivor) return;
	if (UInventoryComponent* Inventory = Survivor->GetInventory(); Inventory && Inventory->IsSwitching()) return;

	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Slot) return;
	const FItemDef& Def = GetItemDef(Slot->Id);
	UStatComponent* Stats = Survivor->GetStats();

	if (Def.IsGun())
	{
		if (Slot->Clip <= 0)
		{
			Reload();
			// 예비 탄약도 없어서 재장전이 안 되면 빈 방아쇠 소리. 자동 무기를 누르고 있어도 매 프레임 나지 않게 간격을 둔다
			if (!IsReloading())
			{
				FireCooldown = 0.3f;
				if (UWeaponFeelComponent* Feel = Survivor->GetWeaponFeel()) Feel->OnDryFire(Def.Id);
			}
			return;
		}
		const float Interval = Def.FireRate > 0.0f ? 1.0f / Def.FireRate : 0.0f;
		FireCooldown = Stats ? Stats->ApplyTime(EStat::AttackSpeed, Interval) : Interval;
		if (Survivor->HasAugment(EEscapeAugment::RapidFire)) FireCooldown *= 0.5f;   // 속사: 연사 속도 2배
		FireGun(Def, *Slot);
	}
	else if (Def.IsMelee())
	{
		if (!Survivor->CanAct()) return;
		SetMeleeCooldown(Stats ? Stats->ApplyTime(EStat::AttackSpeed, Def.SwingTime) : Def.SwingTime);
		EMeleeMove Move = EMeleeMove::Count;
		if (MeleeCombo::SupportsMove(Def.Id, NextMeleeMove))
		{
			Move = NextMeleeMove;
			NextMeleeMove = MeleeCombo::HasFollowUp(Def.Id, Move)
				? static_cast<EMeleeMove>(static_cast<uint8>(Move) + 1) : EMeleeMove::Slash1;
		}
		SwingMelee(Def, Move);
	}
}

void UWeaponComponent::FireGun(const FItemDef& Def, FInventorySlot& Slot)
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World) return;

	Slot.Clip -= 1;
	// 조준 방향은 반동을 넣기 전에 읽는다. OnGunFired가 시점(ControlRotation)을 바로 꺾으므로
	// 순서가 바뀌면 총알이 반동만큼 위로 나가 먼 거리에서 전부 빗나간다 (저격소총 5° = 35m에서 약 3m)
	const FVector Origin = Survivor->GetAimOrigin();
	const FVector AimDir = Survivor->GetAimDirection();

	// TODO 몽타주 Fire: UAL2에 총 클립이 없다 (SurvivorMontage 참고)
	UWeaponFeelComponent* Feel = Survivor->GetWeaponFeel();
	if (Feel) Feel->OnGunFired(Def);
	// 총소리: 주변 좀비가 쏜 사람에게 몰려온다 (서버에서만)
	if (World->HasAuthority())
		AZombieActor::ReportNoise(World, Survivor->GetActorLocation(), GameTuning::ZombieGunNoiseRadius, Survivor);
	const float Spread = GetSpreadDeg(Def);
	const int32 Pellets = FMath::Max(1, Def.Pellets);
	float Damage = Def.Damage;
	if (UStatComponent* Stats = Survivor->GetStats()) Damage *= Stats->Get(EStat::Damage);

	const FCollisionQueryParams Params(Survivor);
	for (int32 i = 0; i < Pellets; ++i)
	{
		FRay Ray;
		Ray.Origin = Origin;
		Ray.Direction = RandomDirectionInCone(AimDir, Spread);
		if (Ray.Direction.SizeSquared() <= SMALL_NUMBER) continue;

		FHitResult Hit;
		const bool bWorldHit = World->RaycastSingle(Ray, Hit, GunTraceDistance, ECollisionChannel::Weapon, Params);
		if (World->HasAuthority())
		{
			if (auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode()))
			{
				FZombieTraceHit CrowdHit;
				const float MaxDistance = bWorldHit ? FMath::Min(Hit.Distance, GunTraceDistance) : GunTraceDistance;
				if (Mode->GetWaveManager().GetHitQuery().Trace(
					Mode->GetWaveManager().GetZombieData(), Ray, MaxDistance, CrowdHit))
				{
					DealCrowdDamage(CrowdHit.Handle, Damage, false);
					if (Feel) Feel->OnBulletImpact(CrowdHit.Position, true);
					continue;
				}
			}
		}
		if (!bWorldHit) continue;
		AActor* HitActor = Hit.HitComponent ? Hit.HitComponent->GetOwner() : nullptr;
		if (Feel) Feel->OnBulletImpact(Hit.ImpactPoint, HitActor && (Cast<AZombieActor>(HitActor) || FindHealth(HitActor)));
		if (HitActor && HitActor != Survivor) DealDamage(HitActor, Damage);
	}
}

void UWeaponComponent::SwingMelee(const FItemDef& Def, EMeleeMove Move)
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	if (!Survivor || !World || !World->GetPersistentLevel()) return;
	if (World->HasAuthority())
	{
		PendingMeleeHit = Def.Id;
		MeleeImpactTime = World->GetTimeSeconds() + FireCooldown * MeleeCombo::GetImpactProgress(Def.Id, Move);
	}

	// 무기마다 L4D2 휘두르기 동작이 다르다: 도끼 = 위에서 내려찍기, 카타나 = 왼→오 가로 베기, 마체테 = 오→왼 짧은 베기
	FString SwingMontage = SurvivorMontage::Swing;
	const int32 CharacterIndex = Survivor->GetSurvivorCharacterIndex();
	if (CharacterIndex >= 0 && CharacterIndex < 4)
	{
		constexpr const char* CharacterNames[] = { "Nick", "Coach", "Rochelle", "Ellis" };
		const char* SwingFile = Def.Id == EItemId::Axe ? "/Swing_Axe.animmontage"
			: Def.Id == EItemId::Machete ? "/Swing_Machete.animmontage"
			: "/Swing_Katana.animmontage";
		SwingMontage = FString("Animations/Survivor/") + CharacterNames[CharacterIndex] + SwingFile;
	}
	// 클립(1.0~1.33초)이 휘두르기 간격(0.6~1.0초, 공격 속도 증강이면 더 짧음)보다 길면
	// 다음 휘두르기가 동작 중간을 끊고 다시 시작한다. 클립 길이를 간격에 맞춰 재생 속도를 올린다
	const float ClipLength = Survivor->PlayAnimMontage(SwingMontage);
	if (ClipLength > FireCooldown && FireCooldown > 0.0f)
		Survivor->PlayAnimMontage(SwingMontage, ClipLength / FireCooldown);
	UWeaponFeelComponent* Feel = Survivor->GetWeaponFeel();
	if (Feel)
	{
		if (Move != EMeleeMove::Count) Feel->OnMeleeComboMove(Def.Id, Move, FireCooldown);
		else Feel->OnMeleeSwing(Def.Id);
	}
}

void UWeaponComponent::TickMeleeHit()
{
	if (PendingMeleeHit == EItemId::None) return;
	ASurvivorCharacter* Survivor = GetSurvivor();
	UWorld* World = GetWorld();
	ULevel* Level = World ? World->GetPersistentLevel() : nullptr;
	const FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Level || !World->HasAuthority() || !Slot || Slot->Id != PendingMeleeHit || !Survivor->CanAct())
	{
		CancelMeleeAttack();
		return;
	}
	if (World->GetTimeSeconds() < MeleeImpactTime) return;

	const FItemDef& Def = GetItemDef(PendingMeleeHit);
	PendingMeleeHit = EItemId::None;
	const bool bGlassKnife = Survivor->HasAugment(EEscapeAugment::GlassKnife);
	ApplyMeleeHit(*Survivor, *Level, Def, bGlassKnife);
	if (bGlassKnife) Survivor->GetHealth()->ApplyDamage({ 1.0f, EDamageSource::Augment, Survivor });
}

void UWeaponComponent::ApplyMeleeHit(ASurvivorCharacter& Survivor, ULevel& Level, const FItemDef& Def, bool bGlassKnife)
{
	const FVector Origin = Survivor.GetActorLocation();
	const FVector Forward = Flatten(Survivor.GetAimDirection());
	if (Forward.SizeSquared() <= SMALL_NUMBER) return;

	float Damage = Def.Damage;
	if (UStatComponent* Stats = Survivor.GetStats()) Damage *= Stats->Get(EStat::Damage);

	// 다중 오버랩 쿼리가 없어서 레벨 액터를 돌며 거리(구) + 각도 검사를 한다.
	if (bGlassKnife) Damage += Def.Damage;
	// 피해 중 액터 목록이 바뀔 수 있으므로 대상을 먼저 모은다.
	TArray<AActor*> Targets;
	for (AActor* Actor : Level.GetActors())
	{
		if (!IsValid(Actor) || Actor == &Survivor) continue;
		if (!Cast<AZombieActor>(Actor) && !FindHealth(Actor)) continue;
		if (!IsInFrontArc(Origin, Forward, Actor, Def.Range, Def.ArcDeg)) continue;
		Targets.Add(Actor);
	}
	// 여러 마리를 베도 소리는 한 번 (가장 먼저 찾은 대상 위치)
	UWeaponFeelComponent* Feel = Survivor.GetWeaponFeel();
	if (Feel && !Targets.IsEmpty())
		Feel->OnMeleeHit(Def.Id, Targets[0]->GetActorLocation());
	int32 ZombieKills = 0;
	for (AActor* Target : Targets)
	{
		if (DealDamage(Target, Damage)) ++ZombieKills;
	}
	if (UWorld* World = GetWorld(); World && World->HasAuthority())
	{
		if (auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode()))
		{
			const TArray<FZombieData>& Zombies = Mode->GetWaveManager().GetZombieData().GetAll();
			bool bCrowdHit = false;
			for (const FZombieData& Zombie : Zombies)
			{
				if (!Zombie.bAlive || Zombie.LOD == EZombieLOD::Combat) continue;
				FVector Offset = Zombie.Position - Origin;
				Offset.Z = 0.0f;
				if (Offset.SizeSquared() > Def.Range * Def.Range ||
					(Offset.SizeSquared() > SMALL_NUMBER &&
					Offset.GetSafeNormal().Dot(Forward) < std::cos(FMath::DegreesToRadians(Def.ArcDeg * 0.5f)))) continue;
				if (!bCrowdHit && Targets.IsEmpty() && Feel) Feel->OnMeleeHit(Def.Id, Zombie.Position);
				bCrowdHit = true;
				if (DealCrowdDamage(Zombie.Handle, Damage, true)) ++ZombieKills;
			}
		}
	}
	Survivor.OnMeleeKills(ZombieKills);
}

bool UWeaponComponent::DealCrowdDamage(FZombieHandle Handle, float Amount, bool bMelee)
{
	UWorld* World = GetWorld();
	if (!World || !World->HasAuthority() || !std::isfinite(Amount) || Amount <= 0.0f) return false;
	auto* Mode = Cast<AEscapeGameMode>(World->GetGameMode());
	if (!Mode) return false;
	FZombieDataStore& Store = Mode->GetWaveManager().GetZombieData();
	FZombieData* Zombie = Store.Find(Handle);
	if (!Zombie || Zombie->LOD == EZombieLOD::Combat) return false;
	const int32 Damage = static_cast<int32>(std::lround(std::clamp(Amount, 1.0f, 1000000.0f)));
	Zombie->Health = FMath::Max(0, Zombie->Health - Damage);
	const int32 RemainingHealth = Zombie->Health;
	const bool bKilled = RemainingHealth == 0;
	if (bKilled)
	{
		Store.Remove(Handle);
		if (ASurvivorCharacter* Killer = GetSurvivor()) Killer->RecordZombieKill(false, bMelee);
		RefillClipOnKill(false);
	}
	LastHitText = std::format("Zombie {}", RemainingHealth);
	LastHitAge = 0.0f;
	return bKilled;
}

void UWeaponComponent::FinishReload()
{
	ReloadTimeLeft = 0.0f;
	const ASurvivorCharacter* Survivor = GetSurvivor();
	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Slot) return;
	const FItemDef& Def = GetItemDef(Slot->Id);
	if (!Def.IsGun()) return;

	const int32 Capacity = Survivor->GetMagazineCapacity(Slot->Id);
	const int32 Needed = Capacity - Slot->Clip;
	if (Needed <= 0) return;
	// 기존 장탄은 버리지 않고 모자란 만큼만 채운다. 샷건 포함 한 번에 장전
	if (Def.HasInfiniteReserve())
	{
		Slot->Clip = Capacity;
		return;
	}
	if (Slot->Id == EItemId::Shotgun)
	{
		// 샷건은 장전 동작마다 한 발씩 이미 넣었다. 프레임이 밀려 못 넣은 탄만 마저 넣는다
		SeatShotgunShells(ShotgunReloadShellCount);
		return;
	}
	const int32 Taken = FMath::Min(Needed, Slot->Reserve);
	Slot->Clip += Taken;
	Slot->Reserve -= Taken;
}

void UWeaponComponent::SeatShotgunShells(int32 UpToShell)
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Slot || Slot->Id != EItemId::Shotgun) return;
	const int32 Capacity = Survivor->GetMagazineCapacity(Slot->Id);
	const bool bInfinite = GetItemDef(Slot->Id).HasInfiniteReserve();
	while (ShotgunShellsSeated < UpToShell && Slot->Clip < Capacity && (bInfinite || Slot->Reserve > 0))
	{
		++Slot->Clip;
		if (!bInfinite) --Slot->Reserve;
		++ShotgunShellsSeated;
	}
}

void UWeaponComponent::RefillClipOnKill(bool bSpecial)
{
	// 흡혈 탄창: 총으로 잡은 좀비마다 들고 있는 총의 탄창에 탄을 돌려준다. 예비 탄약은 쓰지 않는다
	const ASurvivorCharacter* Survivor = GetSurvivor();
	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Slot || !Survivor->HasAugment(EEscapeAugment::VampireMag)) return;
	if (!GetItemDef(Slot->Id).IsGun() || (GetWorld() && GetWorld()->IsNetClient())) return;
	const int32 Refill = bSpecial ? VampireMagSpecialRefill : VampireMagCommonRefill;
	const int32 Capacity = Survivor->GetMagazineCapacity(Slot->Id);
	if (Slot->Clip < Capacity) Slot->Clip = std::min(Slot->Clip + Refill, Capacity);
}

bool UWeaponComponent::TryInterruptReloadToFire()
{
	const ASurvivorCharacter* Survivor = GetSurvivor();
	const FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Survivor || !Slot || Slot->Id != EItemId::Shotgun || !Survivor->HasAugment(EEscapeAugment::QuickReflexes)) return false;
	if (GetWorld() && GetWorld()->IsNetClient()) return false;
	// 이번 장전에서 한 발 이상 들어가야 쏠 수 있다
	if (ShotgunShellsSeated <= 0 || Slot->Clip <= 0) return false;
	ReloadTimeLeft = 0.0f;
	ShotgunReloadShellCount = 0;   // 남은 장전 소리를 몰아서 내지 않게 한다
	ShotgunShellsSeated = 0;
	return true;
}

void UWeaponComponent::ApplyPresentation(const FInventorySlot& InDownedPistol, bool bInAiming,
	float ReloadProgress, float InReloadDuration, uint16 InReloadSequence,
	int32 InShotgunReloadShellCount, float Spread, float HitAge, const FString& HitText)
{
	bUseDownedPistol = !InDownedPistol.IsEmpty();
	DownedPistol = InDownedPistol;
	SetAiming(bInAiming);
	const int16 SequenceDelta = static_cast<int16>(InReloadSequence - PresentedReloadSequence);
	if (SequenceDelta >= 0)
	{
		if (SequenceDelta > 0)
		{
			PresentedReloadSequence = InReloadSequence;
			bPresentedReloadFinished = false;
		}
		if (ReloadProgress < 0.0f)
		{
			ReloadTimeLeft = 0.0f;
			bPresentedReloadFinished = true;
		}
		else if (!bPresentedReloadFinished && InReloadDuration > 0.0f)
		{
			const float ServerRemaining = std::max(0.001f, (1.0f - ReloadProgress) * InReloadDuration);
			if (SequenceDelta > 0 || ReloadTimeLeft <= 0.0f) ReloadTimeLeft = ServerRemaining;
			else ReloadTimeLeft = std::min(ReloadTimeLeft, ServerRemaining);
			ReloadDuration = InReloadDuration;
		}
	}
	// 큰 탄알집이면 한 번에 MagSize보다 많이 넣을 수 있다
	ShotgunReloadShellCount = FMath::Clamp(InShotgunReloadShellCount, 0, GetItemDef(EItemId::Shotgun).MagSize * 2);
	const FInventorySlot* Slot = GetActiveWeaponSlot();
	const EItemId Item = Slot ? Slot->Id : EItemId::None;
	if (Item != PresentedSpreadItem || Spread < 0.0f || PresentedSpread < 0.0f)
		PresentedSpread = Spread;
	PresentedSpreadItem = Item;
	ReplicatedSpread = Spread;
	LastHitAge = HitAge;
	LastHitText = HitText;
}

void UWeaponComponent::TickClientPresentation(float DeltaTime)
{
	// 서버가 보낸 탄퍼짐을 표시 목표로 삼아 패킷 사이에도 조준선이 움직이게 한다.
	PresentedSpread = FMath::FInterpTo(PresentedSpread, ReplicatedSpread, DeltaTime, ReplicatedSpreadInterpSpeed);
}

float UWeaponComponent::GetCurrentSpreadDeg()
{
	if (GetWorld() && GetWorld()->IsNetClient()) return PresentedSpread;
	FInventorySlot* Slot = GetActiveWeaponSlot();
	if (!Slot) return -1.0f;
	const FItemDef& Def = GetItemDef(Slot->Id);
	return Def.IsGun() ? GetSpreadDeg(Def) : -1.0f;
}

float UWeaponComponent::GetSpreadDeg(const FItemDef& Def) const
{
	ASurvivorCharacter* Survivor = GetSurvivor();
	UStatComponent* Stats = Survivor ? Survivor->GetStats() : nullptr;
	return Stats ? Stats->ApplyReduce(EStat::Spread, Def.SpreadDeg) : Def.SpreadDeg;
}

bool UWeaponComponent::DealDamage(AActor* Target, float Amount)
{
	if (!GetWorld() || !GetWorld()->HasAuthority()) return false;
	if (!IsValid(Target) || !std::isfinite(Amount) || Amount <= 0.0f) return false;

	// 헌터·자키에게 깔리거나 올라타인 동료를 맞히면 그 좀비가 대신 맞는다.
	// 두 몸이 겹쳐 있어(자키는 올라탄 동안 충돌도 꺼 둔다) 총알·근접 판정이 아래 생존자에게 먼저 닿기 때문이다
	if (ASurvivorCharacter* Victim = Cast<ASurvivorCharacter>(Target); Victim && Victim != GetOwner())
	{
		AZombieActor* Holder = Victim->FindSpecialHolder();
		if (Holder && !Holder->IsDead() && Holder->TakesHitsForPinnedVictim()) Target = Holder;
	}

	int32 RemainingHealth;
	bool bZombieKilled = false;
	if (AZombieActor* Zombie = Cast<AZombieActor>(Target))
	{
		const bool bWasAlive = !Zombie->IsDead();
		const double ClampedDamage = FMath::Clamp<double>(Amount, 1.0, std::numeric_limits<int32>::max());
		Zombie->ApplyDamage(static_cast<int32>(std::lround(ClampedDamage)), GetOwner());
		RemainingHealth = Zombie->GetHealth();
		bZombieKilled = bWasAlive && Zombie->IsDead();
		if (bZombieKilled)
		{
			// 통계: 특수 좀비는 AZombieActor의 하위 클래스(Tank·Smoker·Hunter·Charger·Spitter)다
			const bool bSpecial = Zombie->GetClass() != AZombieActor::StaticClass();
			const FInventorySlot* Slot = GetActiveWeaponSlot();
			const bool bMelee = Slot && GetItemDef(Slot->Id).IsMelee();
			if (ASurvivorCharacter* Killer = GetSurvivor()) Killer->RecordZombieKill(bSpecial, bMelee);
			RefillClipOnKill(bSpecial);
		}
	}
	else if (UHealthComponent* Health = FindHealth(Target))
	{
		// 생존자가 맞으면 아군 사격 (감소는 생존자 체력 컴포넌트가 한다).
		FDamageInfo Info;
		Info.Amount = Amount;
		Info.Source = EDamageSource::Survivor;
		Info.Instigator = GetOwner();
		Health->ApplyDamage(Info);
		RemainingHealth = static_cast<int32>(Health->GetHealth());
	}
	else return false;

	LastHitText = std::format("{} {}", Target->GetName(), RemainingHealth);
	LastHitAge = 0.0f;
	return bZombieKilled;
}
