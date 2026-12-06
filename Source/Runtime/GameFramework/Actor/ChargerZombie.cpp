#include "EnginePCH.h"
#include "GameFramework/Actor/ChargerZombie.h"
#include "Game/GameTuningLua.h"
#include "Components/ZombieVoiceComponent.h"
#include "Collision/HitResult.h"
#include "Components/CharacterMovementComponent.h"
#include "Components/PathFollowingComponent.h"
#include "Components/SurvivorStatusComponent.h"
#include "Components/ZombieStatusComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include <cmath>

AChargerZombie::AChargerZombie()
{
	SetReplicates(true);
	DisableDefaultCombatTuningScript();
	if (VoiceComponent) VoiceComponent->SetVoiceSet("Charger");
	// 차저 AI: 돌진 거리(4~16m) 안에서 생존자를 보면 포효하고 곧장 돌진한다.
	// 돌진이 쉬는 동안은 간을 보지 않고 천천히 걸어 들어가 주먹으로 친다
	bUseStalkAI = true;
	StalkMinRange = 9.0f;
	StalkMaxRange = 13.0f;
	bApproachToMelee = true;
	bEngageOnSight = true;
	bRetreatAfterAbility = false;
	AbilityWindupTime = 0.6f;
	bUseBaseRightHandMelee = false;

	if (StatusComponent) StatusComponent->InitializeHealth(20);
	DetectionRadius = 22.0f;
	AttackRadius = 2.2f;
	AttackCooldown = 1.6f;
	BulletHitLaunchStrength = 2.0f;
	GetCharacterMovement()->MaxWalkSpeed = NormalWalkSpeed;

	ConfigureZombieAssets(
		"FBX/Charger_All/Charger_All.fbx.bin",
		"Animations/Charger.animblueprint",
		FVector(0.01f, 0.01f, 0.01f),
		FVector(0.0f, 0.0f, -1.0f));
}

void AChargerZombie::ApplySpecialAbilityTuning()
{
	const auto Value = [](const char* Field, float Default)
	{
		return GameTuningLua::GetSpecialZombieValue("Charger", Field, Default);
	};
	NormalWalkSpeed = GetCharacterMovement()->MaxWalkSpeed;
	ChargeMinRange = Value("ChargeMinRange", ChargeMinRange);
	ChargeMaxRange = Value("ChargeMaxRange", ChargeMaxRange);
	ChargeSpeed = Value("ChargeSpeed", ChargeSpeed / WorldToCm) * WorldToCm;
	MaxChargeDuration = Value("MaxChargeDuration", MaxChargeDuration);
	ChargeCooldown = Value("ChargeCooldown", ChargeCooldown);
	BowlLaunchStrength = Value("BowlLaunchStrength", BowlLaunchStrength);
	BowlStaggerTime = Value("BowlStaggerTime", BowlStaggerTime);
	BowlWallCheckDistance = Value("BowlWallCheckDistance", BowlWallCheckDistance);
	WallImpactDamage = static_cast<int32>(std::lround(Value("WallImpactDamage", static_cast<float>(WallImpactDamage))));
	BowlDamage = static_cast<int32>(std::lround(Value("BowlDamage", static_cast<float>(BowlDamage))));
	CarryDamage = static_cast<int32>(std::lround(Value("CarryDamage", static_cast<float>(CarryDamage))));
	PummelDamage = static_cast<int32>(std::lround(Value("PummelDamage", static_cast<float>(PummelDamage))));
	HeavyMeleeDamage = static_cast<int32>(std::lround(Value("HeavyMeleeDamage", static_cast<float>(HeavyMeleeDamage))));
	PummelFallbackInterval = Value("PummelFallbackInterval", PummelFallbackInterval);
}

bool AChargerZombie::CanCharge() const
{
	if (!HasServerAuthority() || IsDead() || AbilityPhase != PhaseIdle)
	{
		return false;
	}
	if (StatusComponent && !StatusComponent->CanUseAbility())
	{
		return false;
	}
	if (ChargeCooldownTimer > 0.0f || !IsValidTarget(Target) || IsHeldByOtherSpecial(Target))
	{
		return false;
	}

	const float DistSq = (Target->GetActorLocation() - GetActorLocation()).SizeSquared();
	return DistSq >= ChargeMinRange * ChargeMinRange && DistSq <= ChargeMaxRange * ChargeMaxRange;
}

void AChargerZombie::StartCharge()
{
	if (!HasServerAuthority() || !IsValidTarget(Target))
	{
		return;
	}

	if (PathFollowingComponent) PathFollowingComponent->CancelMove();

	FVector ToTarget = Target->GetActorLocation() - GetActorLocation();
	ToTarget.Z = 0.0f;
	ChargeDirection = ToTarget.GetSafeNormal();
	if (ChargeDirection.SizeSquared() <= SMALL_NUMBER)
	{
		ChargeDirection = GetActorQuat().GetForwardVector();
		ChargeDirection.Z = 0.0f;
		ChargeDirection = ChargeDirection.GetSafeNormal();
	}

	FaceTargetHorizontal(GetActorLocation() + ChargeDirection * 5.0f);
	BowledActors.Reset();
	CarriedTarget = nullptr;
	ChargeElapsed = 0.0f;

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = ChargeSpeed;
	}

	SetAbilityState(PhaseCharging, nullptr);
	PlayAbilityMontage("Animations/Charger_Charge.animmontage", 1.25f);
}

void AChargerZombie::UpdateCharge(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !HasServerAuthority() || AbilityPhase != PhaseCharging)
	{
		return;
	}

	ChargeElapsed += DeltaTime;
	FaceTargetHorizontal(GetActorLocation() + ChargeDirection * 5.0f);
	AddMovementInput(ChargeDirection, 1.0f);

	// 전방 충돌 검사를 수행해 장애물 벽 충돌을 판정한다
	FHitResult WallHit;
	const FCollisionQueryParams Params(this);
	const FVector SweepStart = GetActorLocation() + FVector(0.0f, 0.0f, 0.1f);
	const bool bHitObstacle = World->SweepSingle(
		FRay(SweepStart, ChargeDirection),
		0.95f,
		0.45f,
		WallHit,
		ECollisionChannel::WorldStatic,
		Params);

	if (World->GetPersistentLevel())
	{
		for (AActor* Actor : World->GetPersistentLevel()->GetActors())
		{
			ACharacter* Candidate = Cast<ACharacter>(Actor);
			if (!IsValidTarget(Candidate) || Candidate == CarriedTarget)
			{
				continue;
			}

			const FVector Delta = Candidate->GetActorLocation() - GetActorLocation();
			const float HorizDistSq = Delta.X * Delta.X + Delta.Y * Delta.Y;
			if (HorizDistSq <= 4.0f && std::fabs(Delta.Z) <= 1.8f)
			{
				OnChargeCollision(Candidate);
			}
		}
	}

	if (CarriedTarget)
	{
		if (!IsActorAliveInWorld(CarriedTarget) || CarriedTarget->IsSurvivorDead())
		{
			ReleaseCarriedVictim();
		}
		else if (CarriedTarget->GetRootComponent())
		{
			const FVector CarryPos = GetActorLocation() + ChargeDirection * 1.15f;
			CarriedTarget->GetRootComponent()->SetWorldLocation(CarryPos, false);
		}
	}

	if (bHitObstacle && WallHit.HitComponent)
	{
		AActor* HitOwner = WallHit.HitComponent->GetOwner();
		if (HitOwner && HitOwner != this && HitOwner != CarriedTarget && !Cast<ACharacter>(HitOwner))
		{
			// 들고 달리던 생존자를 벽에 그대로 들이받는다 (L4D2 차저 벽 충돌 피해)
			if (IsActorAliveInWorld(CarriedTarget) && !CarriedTarget->IsSurvivorDead())
				CarriedTarget->TakeZombieDamage(WallImpactDamage, this);
			OnChargeCollision(HitOwner);
			return;
		}
	}

	if (ChargeElapsed >= MaxChargeDuration)
	{
		FinishCharge(IsActorAliveInWorld(CarriedTarget));
	}
}

void AChargerZombie::OnChargeCollision(AActor* HitActor)
{
	if (!HasServerAuthority() || AbilityPhase != PhaseCharging || !HitActor)
	{
		return;
	}

	if (ACharacter* Survivor = Cast<ACharacter>(HitActor))
	{
		// 다른 특수 좀비에게 붙잡힌 생존자는 들어 올리지도, 쳐 내지도 않는다
		if (!IsValidTarget(Survivor) || IsHeldByOtherSpecial(Survivor))
		{
			return;
		}

		if (!IsActorAliveInWorld(CarriedTarget))
		{
			CarriedTarget = Survivor;
			if (USurvivorStatusComponent* Status = CarriedTarget->GetSurvivorStatusComponent())
			{
				Status->ApplyPinEffect(GetUniqueEffectSourceId(), this);
			}
			CarriedTarget->TakeZombieDamage(CarryDamage, this);
			SetAbilityState(PhaseCharging, CarriedTarget);
			if (CarriedTarget->IsSurvivorDead())
			{
				ReleaseCarriedVictim();
			}
		}
		else if (Survivor != CarriedTarget && !BowledActors.Contains(Survivor))
		{
			BowledActors.Add(Survivor);
			BowlSurvivor(Survivor);
		}
		return;
	}

	// 장애물과 부딪히면 돌진을 종료하고 붙잡은 대상이 있으면 내려찍기로 전환한다
	FinishCharge(IsActorAliveInWorld(CarriedTarget));
}

void AChargerZombie::BowlSurvivor(ACharacter* Survivor)
{
	Survivor->TakeZombieDamage(BowlDamage, this);
	if (Survivor->IsSurvivorDead()) return;

	// L4D2처럼 돌진 방향 앞쪽 + 옆으로 쓸려 날아가고, 떨어진 뒤 잠깐 일어나지 못한다
	FVector SideDir = Survivor->GetActorLocation() - GetActorLocation();
	SideDir.Z = 0.0f;
	SideDir -= ChargeDirection * SideDir.Dot(ChargeDirection);   // 돌진 축에서 벗어난 옆 성분
	SideDir = SideDir.GetSafeNormal();
	if (SideDir.SizeSquared() <= SMALL_NUMBER)
	{
		SideDir = FVector(-ChargeDirection.Y, ChargeDirection.X, 0.0f);
	}
	const FVector FlyDir = (ChargeDirection * 0.8f + SideDir).GetSafeNormal();
	Survivor->LaunchCharacter((FlyDir + FVector(0.0f, 0.0f, 0.5f)).GetSafeNormal(), BowlLaunchStrength);
	Survivor->ApplyStagger(BowlStaggerTime);

	// 날아가는 길에 벽이 있으면 벽에 부딪힌다
	if (UWorld* World = GetWorld())
	{
		FHitResult WallHit;
		const FCollisionQueryParams Params(Survivor);
		const FVector Start = Survivor->GetActorLocation() + FVector(0.0f, 0.0f, 0.5f);
		if (World->RaycastSingle(FRay(Start, FlyDir), WallHit, BowlWallCheckDistance, ECollisionChannel::WorldStatic, Params) &&
			WallHit.HitComponent && !Cast<ACharacter>(WallHit.HitComponent->GetOwner()))
		{
			Survivor->TakeZombieDamage(WallImpactDamage, this);
		}
	}
}

const char* AChargerZombie::GetVictimPoseMontage() const
{
	// 돌진·내리꽂기 동안은 팔에 들린 자세, 짓찧기(Charger_pound)가 시작되면 같은 순간에 짝 자세(Charger_pounded)를 시작한다.
	// 두 클립은 길이(51프레임)와 원점이 같은 짝 애니메이션이라 함께 시작해야 손과 몸이 맞는다
	if (AbilityPhase == PhaseCharging || AbilityPhase == PhaseSlamming) return "Animations/Survivor/Victim_ChargerCarried.animmontage";
	if (AbilityPhase == PhasePummeling) return "Animations/Survivor/Victim_ChargerPounded.animmontage";
	return nullptr;
}

void AChargerZombie::LaunchCharacter(const FVector& Direction, float Strength)
{
	if (AbilityPhase != PhaseIdle) return;
	AZombieActor::LaunchCharacter(Direction, Strength);
}

void AChargerZombie::HoldSlamPose()
{
	// 내리찍는 동안 차저와 생존자를 시작 자리에 고정한다. 총알 반동·다른 좀비의 밀기로 위치·방향이 바뀌면
	// 생존자 메시(차저 원점 기준 짝 애니메이션)가 엉뚱한 곳에 그려진다
	if (UCharacterMovementComponent* Movement = GetCharacterMovement()) Movement->StopMovementImmediately();
	if (GetRootComponent())
		GetRootComponent()->SetWorldLocationAndRotation(SlamAnchorLocation, FRotator(0.0f, SlamAnchorYaw, 0.0f), false);
	if (IsActorAliveInWorld(CarriedTarget) && CarriedTarget->GetRootComponent())
	{
		CarriedTarget->GetRootComponent()->SetWorldLocation(SlamVictimLocation, false);
		if (UCharacterMovementComponent* VictimMovement = CarriedTarget->GetCharacterMovement())
			VictimMovement->StopMovementImmediately();
	}
}

void AChargerZombie::FinishCharge(bool bSlamVictim)
{
	if (!HasServerAuthority())
	{
		return;
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = NormalWalkSpeed;
		Movement->StopMovementImmediately();
	}
	BowledActors.Reset();

	if (bSlamVictim && IsActorAliveInWorld(CarriedTarget) && !CarriedTarget->IsSurvivorDead())
	{
		SlamElapsed = 0.0f;
		SlamAnchorLocation = GetActorLocation();
		SlamAnchorYaw = GetActorRotation().Yaw;
		SlamVictimLocation = CarriedTarget->GetActorLocation();
		SetAbilityState(PhaseSlamming, CarriedTarget);
		PlayAbilityMontage("Animations/Charger_Slam.animmontage", 1.0f);
		return;
	}

	ReleaseCarriedVictim();
	SetAbilityState(PhaseIdle, nullptr);
	ChargeCooldownTimer = ChargeCooldown;
	StopAbilityMontage(0.12f);
}

void AChargerZombie::ReleaseCarriedVictim()
{
	if (IsActorAliveInWorld(CarriedTarget))
	{
		if (USurvivorStatusComponent* Status = CarriedTarget->GetSurvivorStatusComponent())
		{
			Status->ClearEffectsFrom(GetUniqueEffectSourceId());
		}
	}
	CarriedTarget = nullptr;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = NormalWalkSpeed;
	}
}

void AChargerZombie::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	ChargeCooldownTimer = FMath::Max(0.0f, ChargeCooldownTimer - DeltaTime);

	if (AbilityPhase == PhaseCharging)
	{
		UpdateCharge(DeltaTime);
	}
	else if (AbilityPhase == PhaseSlamming)
	{
		HoldSlamPose();
		SlamElapsed += DeltaTime;
		if (!IsActorAliveInWorld(CarriedTarget) || CarriedTarget->IsSurvivorDead())
		{
			ReleaseCarriedVictim();
			SetAbilityState(PhaseIdle, nullptr);
			ChargeCooldownTimer = ChargeCooldown;
			StopAbilityMontage(0.1f);
		}
		else if (SlamElapsed >= 0.85f)
		{
			PummelTimer = 0.0f;
			SetAbilityState(PhasePummeling, CarriedTarget);
			PlayAbilityMontage("Animations/Charger_Pummel.animmontage", 1.0f);
		}
	}
	else if (AbilityPhase == PhasePummeling)
	{
		HoldSlamPose();
		if (!IsActorAliveInWorld(CarriedTarget) || CarriedTarget->IsSurvivorDead())
		{
			ReleaseCarriedVictim();
			SetAbilityState(PhaseIdle, nullptr);
			ChargeCooldownTimer = ChargeCooldown;
			StopAbilityMontage(0.1f);
			return;
		}
		PummelTimer += DeltaTime;
		// 피해는 클립의 PummelHit(1.67초 주기)이 낸다. 이 타이머는 알림이 빠졌을 때의 안전장치라 주기보다 길게 둔다
		if (PummelTimer >= PummelFallbackInterval)
		{
			PummelTimer = 0.0f;
			CarriedTarget->TakeZombieMeleeDamage(PummelDamage, this);
			if (CarriedTarget->IsSurvivorDead())
			{
				ReleaseCarriedVictim();
				SetAbilityState(PhaseIdle, nullptr);
				ChargeCooldownTimer = ChargeCooldown;
				StopAbilityMontage(0.1f);
			}
		}
	}
}

void AChargerZombie::UpdateMovement(float DeltaTime)
{
	if (AbilityPhase != PhaseIdle)
	{
		if (PathFollowingComponent) PathFollowingComponent->CancelMove();
		return;
	}
	// 돌진하지 않을 때는 육중하게 천천히 걷는다 (StartCharge가 ChargeSpeed로 바꾼다)
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = NormalWalkSpeed * ApproachSpeedScale;
	}
	AZombieActor::UpdateMovement(DeltaTime);
}

void AChargerZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (AbilityPhase != PhaseIdle || !IsValidTarget(Target))
	{
		return;
	}

	if (CanCommitSpecialAbility() && CanCharge())
	{
		StartCharge();
		return;
	}

	FVector Diff = Target->GetActorLocation() - GetActorLocation();
	Diff.Z = 0.0f;
	if (Diff.SizeSquared() <= AttackRadius * AttackRadius && AttackTimer <= 0.0f)
	{
		Target->TakeZombieMeleeDamage(HeavyMeleeDamage, this);
		AttackTimer = AttackCooldown;
		AZombieActor::TryPrimaryAttack(DeltaTime);
	}
}

void AChargerZombie::OnAbilityNotify(const FString& NotifyName)
{
	if (!HasServerAuthority() || IsDead())
	{
		return;
	}

	if (NotifyName == "SlamHit" && AbilityPhase == PhaseSlamming)
	{
		if (IsActorAliveInWorld(CarriedTarget) && !CarriedTarget->IsSurvivorDead())
		{
			CarriedTarget->TakeZombieMeleeDamage(HeavyMeleeDamage, this);
			if (CarriedTarget->IsSurvivorDead())
			{
				ReleaseCarriedVictim();
				SetAbilityState(PhaseIdle, nullptr);
				ChargeCooldownTimer = ChargeCooldown;
				StopAbilityMontage(0.1f);
			}
		}
	}
	else if (NotifyName == "PummelHit" && AbilityPhase == PhasePummeling)
	{
		if (IsActorAliveInWorld(CarriedTarget) && !CarriedTarget->IsSurvivorDead())
		{
			PummelTimer = 0.0f;
			CarriedTarget->TakeZombieMeleeDamage(PummelDamage, this);
			if (CarriedTarget->IsSurvivorDead())
			{
				ReleaseCarriedVictim();
				SetAbilityState(PhaseIdle, nullptr);
				ChargeCooldownTimer = ChargeCooldown;
				StopAbilityMontage(0.1f);
			}
		}
	}
}

void AChargerZombie::ApplyDamage(int32 DamageAmount, AActor* DamageInstigator)
{
	if (HasServerAuthority() && DamageAmount > 0 && AbilityPhase == PhasePummeling && GetHealth() - DamageAmount <= 0)
	{
		ReleaseCarriedVictim();
	}
	AZombieActor::ApplyDamage(DamageAmount, DamageInstigator);
}

void AChargerZombie::ReleaseActiveAbilityEffects()
{
	ReleaseCarriedVictim();
	SetAbilityState(PhaseIdle, nullptr);
	StopAbilityMontage(0.1f);
}

void AChargerZombie::ResetPooledAbilityState()
{
	CarriedTarget = nullptr;
	BowledActors.Reset();
	ChargeCooldownTimer = 0.0f;
	ChargeElapsed = 0.0f;
	SlamElapsed = 0.0f;
	PummelTimer = 0.0f;
}
