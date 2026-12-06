#include "EnginePCH.h"
#include "GameFramework/Actor/ChargerZombie.h"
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
	if (ChargeCooldownTimer > 0.0f || !IsValidTarget(Target))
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
		if (!IsValidTarget(Survivor))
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
			CarriedTarget->TakeZombieDamage(1, this);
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
	// 돌진 중 들린 자세 → 내려찍기·짓누르기 중에는 바닥에 깔린 자세 (L4D2 Charger_Carried, Charger_pounded)
	if (AbilityPhase == PhaseCharging) return "Animations/Survivor/Victim_ChargerCarried.animmontage";
	if (AbilityPhase == PhaseSlamming || AbilityPhase == PhasePummeling) return "Animations/Survivor/Victim_ChargerPounded.animmontage";
	return nullptr;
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
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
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
		if (GetCharacterMovement()) GetCharacterMovement()->StopMovementImmediately();
		if (!IsActorAliveInWorld(CarriedTarget) || CarriedTarget->IsSurvivorDead())
		{
			ReleaseCarriedVictim();
			SetAbilityState(PhaseIdle, nullptr);
			ChargeCooldownTimer = ChargeCooldown;
			StopAbilityMontage(0.1f);
			return;
		}
		PummelTimer += DeltaTime;
		if (PummelTimer >= 1.2f)
		{
			PummelTimer = 0.0f;
			CarriedTarget->TakeZombieDamage(1, this);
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
	AZombieActor::UpdateMovement(DeltaTime);
}

void AChargerZombie::TryPrimaryAttack(float DeltaTime)
{
	(void)DeltaTime;
	if (AbilityPhase != PhaseIdle || !IsValidTarget(Target))
	{
		return;
	}

	if (CanCharge())
	{
		StartCharge();
		return;
	}

	FVector Diff = Target->GetActorLocation() - GetActorLocation();
	Diff.Z = 0.0f;
	if (Diff.SizeSquared() <= AttackRadius * AttackRadius && AttackTimer <= 0.0f)
	{
		Target->TakeZombieDamage(2, this);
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
			CarriedTarget->TakeZombieDamage(2, this);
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
			CarriedTarget->TakeZombieDamage(1, this);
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
